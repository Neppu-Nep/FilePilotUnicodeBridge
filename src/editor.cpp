#include "editor.h"
#include "binary_layout.h"
#include "renderer.h"
#include "runtime.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <vector>

namespace fp {

namespace {
constexpr uint64_t selectionTextureTag = 0xe000000000000001ULL;
constexpr size_t maxEditorLayouts = 4;
constexpr size_t editorCacheTarget = 512 * 1024;
constexpr size_t maxEditorSnapshots = 8;
constexpr float positionTolerance = 0.05f;
constexpr float minimumCaretStep = 0.1f;
enum class ArrowCommand : unsigned {
    moveLeft = 0,
    extendLeft = 1,
    moveRight = 2,
    extendRight = 3,
};
constexpr Color selectionHighlight{0.0f, 0.46f, 0.60f, 1.0f};
} // namespace

using PositionFn = unsigned (*)(void*, unsigned);
using BuildEditorFn = void* (*)(void*, void*, void*, void*);
using ClickFn = void (*)(void*, void*, void*, void*);
using DragFn = void* (*)(void*, void*, void*, void*, void*);
using EmitEventFn = void (*)(uintptr_t, void*);
using CreateNodeFn = void* (*)(uintptr_t, uint64_t);
using LookupGlyphFn = void* (*)(void*, unsigned);
using DispatchCommandFn = int (*)(void*, void*, unsigned, void*, unsigned);
static PositionFn nativePreviousPosition, nativeNextPosition;
static BuildEditorFn nativeBuildEditor;
static ClickFn nativeClick;
static DragFn nativeDrag;
static EmitEventFn nativeEmitEvent;
static CreateNodeFn nativeCreateNode;
static LookupGlyphFn nativeLookupGlyph;
static DispatchCommandFn nativeDispatchCommand;
static thread_local void* activeEditor = nullptr;
struct MouseContext {
    void* state = nullptr;
    void* node = nullptr;
    void* font = nullptr;
    bool ready = false;
};
static thread_local MouseContext activeMouse;
struct CaretStop {
    unsigned byteOffset = 0, utf16Position = 0;
    BOOL trailing = FALSE;
    float x = 0;
};
struct EditorLayout {
    std::string utf8;
    std::vector<unsigned> utf16ToUtf8, graphemeBoundaries;
    std::vector<CaretStop> caretStops;
    IDWriteTextLayout* layout = nullptr;
    float fontSize = 0;
    uint64_t lastUse = 0;
    size_t payloadBytes = 0;
    ~EditorLayout() {
        if (layout)
            layout->Release();
    }
};
static std::vector<std::unique_ptr<EditorLayout>> layoutCache;
static uint64_t layoutAccessCounter = 0;
static size_t cachedPayloadBytes = 0;
struct EditorSnapshot {
    void* textNode = nullptr;
    void* font = nullptr;
    Text paintedText{};
    unsigned caretByte = 0, anchorByte = 0;
    uint64_t frame = 0, blinkStart = 0;
    // A byte offset can have two screen positions at a change in text direction.
    CaretStop affinity{};
    bool hasAffinity = false;
    std::vector<DWRITE_HIT_TEST_METRICS> regions;
};
static std::map<void*, EditorSnapshot> snapshots;
static const Text* editorText(void* state) {
    return &nativeField<Text>(state, layout::editor::text);
}
static bool needsWindowsEditing(const Text* text) {
    // Caret and anchor positions are stored in 16-bit fields by File Pilot.
    return text && text->size <= std::numeric_limits<uint16_t>::max() && needsWindowsText(text);
}
static unsigned short& caretOffset(void* state) {
    return nativeField<unsigned short>(state, layout::editor::caret);
}
static unsigned short& anchorOffset(void* state) {
    return nativeField<unsigned short>(state, layout::editor::anchor);
}
static EditorSnapshot& snapshotFor(void* state) {
    auto snapshot = snapshots.find(state);
    if (snapshot == snapshots.end()) {
        if (snapshots.size() >= maxEditorSnapshots)
            snapshots.erase(
                std::min_element(
                    snapshots.begin(), snapshots.end(), [](const auto& a, const auto& b) {
                        return a.second.frame < b.second.frame;
                    }));
        snapshot = snapshots.emplace(state, EditorSnapshot{}).first;
    }
    return snapshot->second;
}
struct GraphemeApi {
    using Open = void* (*)(int, const char*, const wchar_t*, int, int*);
    using Next = int (*)(void*);
    using Close = void (*)(void*);
    HMODULE module = nullptr;
    Open open = nullptr;
    Next next = nullptr;
    Close close = nullptr;
    GraphemeApi() {
        module = LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (module) {
            open = (Open)GetProcAddress(module, "ubrk_open");
            next = (Next)GetProcAddress(module, "ubrk_next");
            close = (Close)GetProcAddress(module, "ubrk_close");
        }
    }
    bool ready() const {
        return open && next && close;
    }
};
// The text has already passed UTF-8 validation. Map each UTF-16 position back to bytes.
static bool
buildCaretStops(EditorLayout& editor, const std::wstring& utf16, const GraphemeApi& graphemes) {
    editor.utf16ToUtf8.push_back(0);
    unsigned byteOffset = 0;
    while (byteOffset < editor.utf8.size()) {
        const auto firstByte = static_cast<unsigned char>(editor.utf8[byteOffset]);
        const unsigned characterBytes = firstByte < 0x80   ? 1
                                        : firstByte < 0xe0 ? 2
                                        : firstByte < 0xf0 ? 3
                                                           : 4;
        if (characterBytes == 4) // A four-byte UTF-8 character takes two UTF-16 units.
            editor.utf16ToUtf8.push_back(byteOffset);
        byteOffset += characterBytes;
        editor.utf16ToUtf8.push_back(byteOffset);
    }
    if (editor.utf16ToUtf8.size() != utf16.size() + 1)
        return false;

    // ICU's character iterator keeps a base letter and its combining marks together.
    constexpr int characterBreak = 0; // UBRK_CHARACTER
    int status = 0;
    std::unique_ptr<void, GraphemeApi::Close> breaks(
        graphemes.open(
            characterBreak, "und", utf16.data(), static_cast<int>(utf16.size()), &status),
        graphemes.close);
    if (!breaks || status > 0)
        return false;
    editor.graphemeBoundaries.push_back(0);
    for (int boundary = graphemes.next(breaks.get()); boundary >= 0;
         boundary = graphemes.next(breaks.get()))
        editor.graphemeBoundaries.push_back(static_cast<unsigned>(boundary));
    breaks.reset();

    // At a left-to-right/right-to-left boundary, one offset can have two screen positions.
    for (unsigned boundary : editor.graphemeBoundaries) {
        const unsigned bytePosition = editor.utf16ToUtf8[boundary];
        float x, y;
        DWRITE_HIT_TEST_METRICS hit{};
        if (SUCCEEDED(editor.layout->HitTestTextPosition(boundary, FALSE, &x, &y, &hit)))
            editor.caretStops.push_back({bytePosition, boundary, FALSE, x});
        if (boundary) {
            const unsigned previous = boundary - 1;
            if (SUCCEEDED(editor.layout->HitTestTextPosition(previous, TRUE, &x, &y, &hit)))
                editor.caretStops.push_back({bytePosition, previous, TRUE, x});
        }
    }
    std::stable_sort(
        editor.caretStops.begin(), editor.caretStops.end(), [](const auto& a, const auto& b) {
            return a.x < b.x;
        });
    return !editor.caretStops.empty();
}

// Caller holds textMutex. An oversized layout can occupy the cache by itself.
static EditorLayout* findEditorLayout(void* font, const Text* text) {
    if (!font || !needsWindowsEditing(text))
        return nullptr;
    const float fontSize = layout::font::readEmSize(font);
    for (auto& cached : layoutCache) {
        if (cached->fontSize == fontSize && cached->utf8.size() == text->size &&
            !memcmp(cached->utf8.data(), text->data, text->size)) {
            cached->lastUse = ++layoutAccessCounter;
            return cached.get();
        }
    }
    static const GraphemeApi graphemes;
    if (!graphemes.ready())
        return nullptr;
    const auto* shared = findTextLayout(font, text);
    if (!shared)
        return nullptr;
    auto cached = std::make_unique<EditorLayout>();
    cached->utf8.assign(text->data, text->size);
    cached->fontSize = fontSize;
    cached->layout = shared->layout;
    cached->layout->AddRef();
    cached->lastUse = ++layoutAccessCounter;
    if (!buildCaretStops(*cached, shared->text, graphemes))
        return nullptr;
    cached->payloadBytes = cached->utf8.size() +
                           sizeof(unsigned) * (cached->utf16ToUtf8.capacity() +
                                               cached->graphemeBoundaries.capacity()) +
                           sizeof(CaretStop) * cached->caretStops.capacity();
    while (!layoutCache.empty() &&
           (layoutCache.size() >= maxEditorLayouts ||
            cachedPayloadBytes + cached->payloadBytes > editorCacheTarget)) {
        auto victim = std::min_element(
            layoutCache.begin(), layoutCache.end(), [](const auto& a, const auto& b) {
                return a->lastUse < b->lastUse;
            });
        cachedPayloadBytes -= (*victim)->payloadBytes;
        layoutCache.erase(victim);
    }
    auto result = cached.get();
    cachedPayloadBytes += cached->payloadBytes;
    layoutCache.push_back(std::move(cached));
    return result;
}
static unsigned utf16Position(const EditorLayout& cached, unsigned byteOffset) {
    const auto position =
        std::lower_bound(cached.utf16ToUtf8.begin(), cached.utf16ToUtf8.end(), byteOffset);
    return static_cast<unsigned>(position - cached.utf16ToUtf8.begin());
}
static CaretStop
stopForOffset(const EditorSnapshot& view, const EditorLayout& cached, unsigned byteOffset) {
    if (view.hasAffinity && view.affinity.byteOffset == byteOffset) {
        auto i =
            std::find_if(cached.caretStops.begin(), cached.caretStops.end(), [&](const auto& s) {
                return s.byteOffset == byteOffset &&
                       s.utf16Position == view.affinity.utf16Position &&
                       s.trailing == view.affinity.trailing;
            });
        if (i != cached.caretStops.end())
            return *i;
    }
    for (auto& s : cached.caretStops)
        if (s.byteOffset == byteOffset && !s.trailing)
            return s;
    for (auto& s : cached.caretStops)
        if (s.byteOffset == byteOffset)
            return s;
    return cached.caretStops.back();
}
static void rememberCaret(void* state, const CaretStop& stop) {
    auto& snapshot = snapshotFor(state);
    snapshot.affinity = stop;
    snapshot.hasAffinity = true;
}
static unsigned adjacentBoundary(void* state, unsigned position, bool forward) {
    const auto nativePosition = forward ? nativeNextPosition : nativePreviousPosition;
    auto text = editorText(state);
    if (!unicodeRenderingEnabled() || !needsWindowsEditing(text))
        return nativePosition(state, position);
    try {
        std::lock_guard<std::mutex> guard(textMutex);
        auto snapshot = snapshots.find(state);
        void* font = snapshot == snapshots.end() ? nullptr : snapshot->second.font;
        EditorLayout* cached = findEditorLayout(font, text);
        if (cached) {
            unsigned best = forward ? (unsigned)text->size : 0;
            for (unsigned boundary : cached->graphemeBoundaries) {
                unsigned byteOffset = cached->utf16ToUtf8[boundary];
                if (forward && byteOffset > position)
                    return byteOffset;
                if (!forward && byteOffset < position)
                    best = byteOffset;
            }
            return best;
        }
    } catch (...) {
    }
    return nativePosition(state, position);
}
static unsigned
previousPositionHook(void* state, unsigned position, uintptr_t, uintptr_t, uintptr_t, uintptr_t) {
    return adjacentBoundary(state, position, false);
}
static unsigned
nextPositionHook(void* state, unsigned position, uintptr_t, uintptr_t, uintptr_t, uintptr_t) {
    return adjacentBoundary(state, position, true);
}

// The native text node is available here. Keep the selection rectangles for the later draw.
static void updateEditorSnapshot(void* state) {
    auto& snapshot = snapshotFor(state);
    const Text painted =
        snapshot.textNode ? nativeField<Text>(snapshot.textNode, layout::node::text) : Text{};
    const unsigned caret = caretOffset(state);
    const unsigned anchor = anchorOffset(state);
    if (snapshot.caretByte != caret || snapshot.anchorByte != anchor ||
        snapshot.paintedText.data != painted.data || snapshot.paintedText.size != painted.size)
        snapshot.blinkStart = GetTickCount64();
    snapshot.caretByte = caret;
    snapshot.anchorByte = anchor;
    snapshot.paintedText = painted;
    snapshot.regions.clear();

    const auto* cached = findEditorLayout(snapshot.font, editorText(state));
    if (!cached || caret == anchor)
        return;
    const unsigned start = utf16Position(*cached, std::min(caret, anchor));
    const unsigned end = utf16Position(*cached, std::max(caret, anchor));
    UINT32 count = 0;
    cached->layout->HitTestTextRange(start, end - start, 0, 0, nullptr, 0, &count);
    snapshot.regions.resize(count);
    if (count && FAILED(cached->layout->HitTestTextRange(
                     start, end - start, 0, 0, snapshot.regions.data(), count, &count)))
        snapshot.regions.clear();
}

static void*
buildEditorHook(void* context, void* node, void* state, void* options, uintptr_t, uintptr_t) {
    // The measure and node hooks run inside the native editor call and need its state.
    void* previousEditor = activeEditor;
    activeEditor =
        (unicodeRenderingEnabled() && needsWindowsEditing(editorText(state))) ? state : nullptr;
    if (activeEditor) {
        try {
            std::lock_guard<std::mutex> guard(textMutex);
            auto& snapshot = snapshotFor(state);
            snapshot.frame = runtime.presentedFrames.load();
            snapshot.textNode = nullptr;
        } catch (...) {
            activeEditor = nullptr;
        }
    }
    void* result = nativeBuildEditor(context, node, state, options);
    if (activeEditor) {
        try {
            std::lock_guard<std::mutex> guard(textMutex);
            updateEditorSnapshot(state);
        } catch (...) {
        }
    }
    activeEditor = previousEditor;
    return result;
}

// File Pilot measures a prefix to place the caret. Use its position in the full layout.
void measureEditorCaret(void* font, const Text* prefix, uint64_t& result, uintptr_t caller) {
    if (!activeEditor)
        return;
    const uintptr_t returnOffset =
        caller - runtime.imageBase -
        runtime.editorSymbols.functions[editorDiscovery::editorIndex].rva;
    try {
        std::lock_guard<std::mutex> guard(textMutex);
        auto& snapshot = snapshotFor(activeEditor);
        snapshot.font = font;
        snapshot.frame = runtime.presentedFrames.load();
        const auto* full = editorText(activeEditor);
        if (prefix->data != full->data || prefix->size > full->size)
            return;
        auto cached = findEditorLayout(font, full);
        if (!cached)
            return;
        const auto& calls = runtime.editorSymbols.calls;
        if (returnOffset == calls.measureCaret || returnOffset == calls.measureScrollAnchor) {
            const auto caret =
                stopForOffset(snapshot, *cached, static_cast<unsigned>(prefix->size));
            const auto width = static_cast<uint32_t>(std::max(0.f, std::ceil(caret.x)));
            const auto height = static_cast<uint32_t>(result >> 32);
            result = packTextSize(width, height);
        }
    } catch (...) {
    }
}

static void*
createNodeHook(uintptr_t key, uint64_t flags, uintptr_t, uintptr_t, uintptr_t, uintptr_t caller) {
    void* node = nativeCreateNode(key, flags);
    if (!activeEditor)
        return node;
    const uintptr_t returnOffset =
        caller - runtime.imageBase -
        runtime.editorSymbols.functions[editorDiscovery::editorIndex].rva;
    try {
        std::lock_guard<std::mutex> guard(textMutex);
        auto& snapshot = snapshotFor(activeEditor);
        // Match the text node to this editor when the renderer paints it later.
        const auto& calls = runtime.editorSymbols.calls;
        if (returnOffset == calls.createText)
            snapshot.textNode = node;
        if (returnOffset == calls.createSelection ||
            returnOffset == calls.createSelectionAnimation || returnOffset == calls.createCaret) {
            // The bridge paints the caret and selection for this layout.
            if (findEditorLayout(snapshot.font, editorText(activeEditor)))
                nativeField<uint64_t>(node, layout::node::flags) &=
                    ~layout::node::backgroundAndBorder;
        }
    } catch (...) {
    }
    return node;
}
static MouseContext mouseContextFor(void* state, void* node, void* font) {
    if (!state || !unicodeRenderingEnabled())
        return {};
    try {
        const auto* text = editorText(state);
        if (!needsWindowsEditing(text))
            return {};
        std::lock_guard<std::mutex> guard(textMutex);
        if (findEditorLayout(font, text))
            return {state, node, font, true};
    } catch (...) {
    }
    return {};
}
static void clickHook(void* context, void* node, void* font, void* state, uintptr_t, uintptr_t) {
    const auto previousMouse = activeMouse;
    activeMouse = mouseContextFor(state, node, font);
    nativeClick(context, node, font, state);
    activeMouse = previousMouse;
}
static void* dragHook(void* result, void* font, void* node, void* context, void* state, uintptr_t) {
    const auto previousMouse = activeMouse;
    activeMouse = mouseContextFor(state, node, font);
    void* value = nativeDrag(result, font, node, context, state);
    activeMouse = previousMouse;
    return value;
}
static bool calledFromEditor(uintptr_t caller, size_t functionIndex, size_t returnOffset) {
    return caller ==
           runtime.imageBase + runtime.editorSymbols.functions[functionIndex].rva + returnOffset;
}

static void*
glyphHook(void* font, unsigned codePoint, uintptr_t, uintptr_t, uintptr_t, uintptr_t caller) {
    using namespace editorDiscovery;
    if (activeMouse.ready &&
        (calledFromEditor(caller, clickIndex, runtime.editorSymbols.calls.clickGlyph) ||
         calledFromEditor(caller, dragIndex, runtime.editorSymbols.calls.dragGlyph))) {
        // The result is used only as an advance by these two guarded callers. Their
        // temporary positions are replaced before the native cursor event is queued.
        static thread_local float placeholderGlyph[8]{};
        return placeholderGlyph;
    }
    return nativeLookupGlyph(font, codePoint);
}
static CaretStop nearestCaretStop(const EditorLayout& cached, float x) {
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS hit{};
    cached.layout->HitTestPoint(x, 0, &trailing, &inside, &hit);
    auto nearest = cached.caretStops.front();
    float closestDistance = std::numeric_limits<float>::infinity();
    for (const auto& stop : cached.caretStops) {
        float distance = std::abs(stop.x - x);
        bool matchesHit = stop.utf16Position == hit.textPosition && stop.trailing == trailing;
        if (distance < closestDistance - positionTolerance ||
            (std::abs(distance - closestDistance) < positionTolerance && matchesHit)) {
            nearest = stop;
            closestDistance = distance;
        }
    }
    return nearest;
}

// Replace File Pilot's provisional click or drag offsets before it queues the event.
static void correctMouseEvent(void* event) {
    const auto input = activeMouse;
    auto cached = findEditorLayout(input.font, editorText(input.state));
    if (!cached || cached->caretStops.empty())
        return;

    auto ui = *reinterpret_cast<void**>(runtime.imageBase + runtime.editorSymbols.uiGlobal);
    const auto& bounds = nativeField<Rect>(input.node, layout::node::bounds);
    auto mouse = nativeField<int*>(ui, layout::input::mousePosition);
    // File Pilot derives the scroll property's key from the text node key and suffix.
    uintptr_t key = nativeField<uintptr_t>(input.node, layout::node::key);
    auto suffix =
        reinterpret_cast<const signed char*>(runtime.imageBase + runtime.editorSymbols.mouseSuffix);
    for (size_t index = 0; index < sizeof(layout::input::scrollKeySuffix) - 1; ++index) {
        key = key * layout::input::keyHashMultiplier + suffix[index];
    }
    using FindPropertyFn = void* (*)(uintptr_t);
    auto findProperty = reinterpret_cast<FindPropertyFn>(
        runtime.imageBase + runtime.editorSymbols.functions[editorDiscovery::propertyIndex].rva);
    void* property = findProperty(key);
    double scroll = nativeField<double>(property, layout::scrollProperty::horizontalOffset);
    float currentX = static_cast<float>(
        std::clamp(mouse[0], bounds.left, bounds.right) - bounds.left +
        static_cast<int>(std::round(scroll)));
    float initialX = static_cast<float>(
        std::clamp(nativeField<int>(ui, layout::input::dragStartX), bounds.left, bounds.right) -
        bounds.left + nativeField<int>(ui, layout::input::dragStartScrollX));

    auto current = nearestCaretStop(*cached, currentX);
    auto initial = nearestCaretStop(*cached, initialX);
    caretOffset(input.state) = static_cast<unsigned short>(current.byteOffset);
    anchorOffset(input.state) = static_cast<unsigned short>(initial.byteOffset);
    rememberCaret(input.state, current);
    nativeField<unsigned>(event, layout::cursorEvent::bytePosition) = current.byteOffset;
}

static void
emitEventHook(uintptr_t key, void* event, uintptr_t, uintptr_t, uintptr_t, uintptr_t caller) {
    using namespace editorDiscovery;
    if (activeMouse.ready &&
        (calledFromEditor(caller, clickIndex, runtime.editorSymbols.calls.clickCursorEvent) ||
         calledFromEditor(caller, dragIndex, runtime.editorSymbols.calls.dragCursorEvent))) {
        try {
            std::lock_guard<std::mutex> guard(textMutex);
            correctMouseEvent(event);
        } catch (...) {
        }
    }
    nativeEmitEvent(key, event);
}
static CaretStop arrowDestination(
    void* state, EditorSnapshot& snapshot, EditorLayout& layout, bool moveRight,
    bool extendSelection) {
    auto current = stopForOffset(snapshot, layout, caretOffset(state));
    if (!extendSelection && caretOffset(state) != anchorOffset(state)) {
        // An unmodified arrow collapses a selection to its left or right visual edge.
        auto anchor = stopForOffset(snapshot, layout, anchorOffset(state));
        bool keepCaret = moveRight ? current.x >= anchor.x : current.x <= anchor.x;
        return keepCaret ? current : anchor;
    }

    auto destination = current;
    float nearestDistance = std::numeric_limits<float>::infinity();
    for (const auto& stop : layout.caretStops) {
        float distance = moveRight ? stop.x - current.x : current.x - stop.x;
        if (distance > minimumCaretStep && distance < nearestDistance - positionTolerance) {
            destination = stop;
            nearestDistance = distance;
        }
    }
    return destination;
}

static bool moveEditorCarets(void* firstState, ArrowCommand command) {
    const bool rightward =
        command == ArrowCommand::moveRight || command == ArrowCommand::extendRight;
    const bool extendSelection =
        command == ArrowCommand::extendLeft || command == ArrowCommand::extendRight;
    std::lock_guard<std::mutex> guard(textMutex);
    std::vector<std::pair<void*, CaretStop>> moves;

    // Resolve every linked editor first so a native fallback starts with the original selection.
    for (void* state = firstState; state;
         state = nativeField<void*>(state, layout::editor::nextState)) {
        auto snapshot = snapshots.find(state);
        if (snapshot == snapshots.end() || moves.size() >= maxEditorSnapshots)
            return false;
        auto layout = findEditorLayout(snapshot->second.font, editorText(state));
        if (!layout || layout->caretStops.empty())
            return false;
        moves.emplace_back(
            state, arrowDestination(state, snapshot->second, *layout, rightward, extendSelection));
    }

    for (const auto& [state, stop] : moves) {
        caretOffset(state) = static_cast<unsigned short>(stop.byteOffset);
        if (!extendSelection)
            anchorOffset(state) = caretOffset(state);
        rememberCaret(state, stop);
    }
    return true;
}

static int
commandHook(void* context, void* state, unsigned command, void* events, unsigned flags, uintptr_t) {
    if (command <= static_cast<unsigned>(ArrowCommand::extendRight) && flags == 0 && state &&
        unicodeRenderingEnabled() && needsWindowsEditing(editorText(state))) {
        try {
            if (moveEditorCarets(state, static_cast<ArrowCommand>(command)))
                return 1;
        } catch (...) {
        }
    }
    return nativeDispatchCommand(context, state, command, events, flags);
}
static unsigned char solidPixel = 255;
static Texture solidTexture;
static void paintSolidRect(Rect bounds, const Color& color) {
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top)
        return;
    if (!solidTexture.pixels) {
        solidTexture.pixels = &solidPixel;
        solidTexture.width = solidTexture.height = 1;
        solidTexture.opaqueResource = reinterpret_cast<uintptr_t>(&solidTexture);
        solidTexture.opaqueGeneration = selectionTextureTag;
    }
    QuadPaint paint;
    paint.color = color;
    auto submit = reinterpret_cast<SubmitQuadFn>(
        runtime.imageBase + runtime.rendererSymbols.functions[discovery::quadIndex].rva);
    submit(&bounds, &solidTexture, &paint);
}
void paintEditorSelection(
    void* font, const Rect* rect, const Text* text, const Color* color, const TextStyle* style) {
    try {
        for (auto& item : snapshots) {
            auto& snapshot = item.second;
            if (snapshot.frame != runtime.presentedFrames.load() ||
                snapshot.paintedText.data != text->data || snapshot.paintedText.size != text->size)
                continue;
            auto cached = findEditorLayout(font, text);
            if (!cached)
                return;
            float height = layout::font::readVerticalMetrics(font).height;
            if (height < 1)
                height = rect->bottom - rect->top;
            int top = (int)std::floor(
                rect->top +
                (style ? style->verticalAlignment : 0) * ((rect->bottom - rect->top) - height));
            for (auto& m : snapshot.regions)
                paintSolidRect(
                    {rect->left + (int)std::floor(m.left), top,
                     rect->left + (int)std::ceil(m.left + m.width), top + (int)std::ceil(height)},
                    selectionHighlight);
            auto stop = stopForOffset(snapshot, *cached, snapshot.caretByte);
            int x = rect->left + (int)std::round(stop.x);
            UINT blink = GetCaretBlinkTime();
            if (!blink || blink == INFINITE ||
                ((GetTickCount64() - snapshot.blinkStart) / blink) % 2 == 0)
                paintSolidRect({x, top, x + 1, top + (int)std::ceil(height)}, *color);
            return;
        }
    } catch (...) {
    }
}
// Adapt File Pilot's calling convention before invoking the editor callback.
template <class Callback, class Native>
static bool prepareEditorHook(
    std::vector<InlineHook>& hooks, const FunctionMatch& function, Callback callback,
    Native& original) {
    void* bridge = createRegisterBridge(reinterpret_cast<void*>(callback));
    if (!bridge)
        return false;
    original = reinterpret_cast<Native>(prepareHook(hooks, function, bridge));
    return original != nullptr;
}

bool prepareEditorHooks(std::vector<InlineHook>& hooks) {
    using namespace editorDiscovery;
    const auto& functions = runtime.editorSymbols.functions;
    const auto glyph = runtime.rendererSymbols.functions[discovery::glyphLookupIndex];
    return prepareEditorHook(
               hooks, functions[previousIndex], previousPositionHook, nativePreviousPosition) &&
           prepareEditorHook(hooks, functions[nextIndex], nextPositionHook, nativeNextPosition) &&
           prepareEditorHook(hooks, functions[editorIndex], buildEditorHook, nativeBuildEditor) &&
           prepareEditorHook(hooks, functions[clickIndex], clickHook, nativeClick) &&
           prepareEditorHook(hooks, functions[dragIndex], dragHook, nativeDrag) &&
           prepareEditorHook(hooks, functions[emitIndex], emitEventHook, nativeEmitEvent) &&
           prepareEditorHook(hooks, functions[createIndex], createNodeHook, nativeCreateNode) &&
           prepareEditorHook(hooks, glyph, glyphHook, nativeLookupGlyph) &&
           prepareEditorHook(hooks, functions[commandIndex], commandHook, nativeDispatchCommand);
}

} // namespace fp
