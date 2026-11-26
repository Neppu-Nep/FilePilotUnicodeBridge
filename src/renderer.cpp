#include "renderer.h"
#include "binary_layout.h"
#include "editor.h"
#include "runtime.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <string_view>
#include <tuple>
#include <vector>
#include <wrl/client.h>

namespace fp {
namespace {
constexpr uint64_t pendingTextTextureTag = 0xf000000000000000ULL;
constexpr int bitmapPadding = 3;
constexpr float minimumFontSize = 4;
constexpr float maximumFontSize = 256;
constexpr float unboundedLayoutWidth = 32768;
constexpr float singleLineLayoutHeight = 4096;
constexpr unsigned ellipsisTruncation = 1;

struct LayoutKey {
    float fontSize;
    int availableWidth;
    int truncation;
    std::string utf8;

    bool operator<(const LayoutKey& other) const {
        return std::tie(fontSize, availableWidth, truncation, utf8) <
               std::tie(other.fontSize, other.availableWidth, other.truncation, other.utf8);
    }
};
} // namespace

struct BitmapSlot {
    Texture texture;
    std::vector<unsigned char> pixels;
    TextLayout* owner = nullptr;
    uint64_t lastFrame = 0, lastUse = 0;
};
TextLayout::~TextLayout() {
    if (bitmap)
        bitmap->owner = nullptr;
    if (layout)
        layout->Release();
}
std::mutex textMutex;
static IDWriteFactory* textFactory = nullptr;
static IDWriteGdiInterop* gdi = nullptr;
static IDWriteRenderingParams* renderingParams = nullptr;
static std::vector<std::unique_ptr<BitmapSlot>> bitmapSlots;
// Destroy layouts before their bitmap slots.
static std::map<LayoutKey, std::unique_ptr<TextLayout>> textLayouts;
static uint64_t accessCounter = 0;
static uint64_t pendingTextureVersion = 0;

static DrawTextFn nativeDrawText;
static MeasureTextFn nativeMeasureText;
static size_t cachedBitmapBytes = 0;
static bool drawUnicodeText(void*, const Rect*, const Text*, const Color*, const TextStyle*);
static bool measureUnicodeText(void*, const Text*, int, Text*, uint64_t&);

// The menu footer is plain, untrimmed text. File list rows use ellipsis trimming.
static bool drawVersionFooter(
    void* arena, void* font, const Rect* rect, const Text* text, const Color* color,
    const TextStyle* style) {
    constexpr std::string_view prefix = "FILE PILOT v";
    constexpr std::string_view channel = " [Beta]";
    constexpr std::string_view marker = " + Unicode";
    constexpr std::string_view dateSeparator = " - ";
    constexpr size_t maxFooterBytes = 64;
    constexpr size_t dateBytes = sizeof("MMM DD YYYY") - 1;
    constexpr size_t fixedFooterBytes =
        prefix.size() + dateSeparator.size() + dateBytes + channel.size();
    if (!style || style->truncate != 0 || !text || !text->data || text->size < fixedFooterBytes ||
        text->size > maxFooterBytes)
        return false;

    const std::string_view footer(text->data, text->size);
    if (footer.substr(0, prefix.size()) != prefix ||
        footer.substr(footer.size() - channel.size()) != channel)
        return false;

    const auto separator = footer.find(dateSeparator, prefix.size());
    if (separator == std::string_view::npos ||
        separator + dateSeparator.size() + dateBytes + channel.size() != footer.size())
        return false;
    const auto version = footer.substr(prefix.size(), separator - prefix.size());
    const auto date = footer.substr(separator + dateSeparator.size(), dateBytes);
    if (std::count(version.begin(), version.end(), '.') != 2 ||
        version.find_first_not_of("0123456789.") != std::string_view::npos || date[3] != ' ' ||
        date[6] != ' ' ||
        date.substr(4, 2).find_first_not_of(" 0123456789") != std::string_view::npos ||
        date.substr(7).find_first_not_of("0123456789") != std::string_view::npos)
        return false;

    // Use the date's space to fit the marker in the existing footer width.
    char label[maxFooterBytes + 1]{};
    memcpy(label, footer.data(), separator);
    memcpy(label + separator, channel.data(), channel.size());
    memcpy(label + separator + channel.size(), marker.data(), marker.size());
    const Text annotated{label, separator + channel.size() + marker.size()};
    nativeDrawText(arena, font, rect, &annotated, color, style);
    return true;
}

// The draw and measure hooks share the DirectWrite layout and fall back to File Pilot.
static void drawTextHook(
    void* arena, void* font, const Rect* rect, const Text* text, const Color* color,
    const TextStyle* style) {
    if (unicodeRenderingEnabled()) {
        if (drawVersionFooter(arena, font, rect, text, color, style))
            return;
        if (needsWindowsText(text) && drawUnicodeText(font, rect, text, color, style))
            return;
    }
    nativeDrawText(arena, font, rect, text, color, style);
}

static uint64_t measureTextHook(void* font, const Text* text, int maximum, Text* fitted) {
    const bool enabled = unicodeRenderingEnabled();
    uint64_t result = 0;
    if (!enabled || !needsWindowsText(text) ||
        !measureUnicodeText(font, text, maximum, fitted, result))
        result = nativeMeasureText(font, text, maximum, fitted);
    if (enabled)
        measureEditorCaret(font, text, result, (uintptr_t)__builtin_return_address(0));
    return result;
}

bool prepareRendererHooks(std::vector<InlineHook>& hooks) {
    const auto& renderer = runtime.rendererSymbols;
    nativeDrawText = reinterpret_cast<DrawTextFn>(prepareHook(
        hooks, renderer.functions[discovery::drawIndex], reinterpret_cast<void*>(drawTextHook)));
    if (!nativeDrawText)
        return false;
    nativeMeasureText = reinterpret_cast<MeasureTextFn>(prepareHook(
        hooks, renderer.functions[discovery::measureIndex],
        reinterpret_cast<void*>(measureTextHook)));
    return nativeMeasureText != nullptr;
}

// DirectWrite calls this adapter to paint shaped glyphs into a memory bitmap.
class GlyphBitmapRenderer : public IDWriteTextRenderer {
    IDWriteBitmapRenderTarget* target;

  public:
    explicit GlyphBitmapRenderer(IDWriteBitmapRenderTarget* bitmap) : target(bitmap) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id == __uuidof(IUnknown) || id == __uuidof(IDWritePixelSnapping) ||
            id == __uuidof(IDWriteTextRenderer)) {
            *out = this;
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        // The adapter lives on the stack for the synchronous Draw call.
        return 2;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        return 1;
    }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* v) override {
        *v = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* m) override {
        *m = {1, 0, 0, 1, 0, 0};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* p) override {
        *p = 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(
        void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE m, const DWRITE_GLYPH_RUN* run,
        const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) override {
        RECT box{};
        return target->DrawGlyphRun(x, y, m, run, renderingParams, RGB(255, 255, 255), &box);
    }
    HRESULT STDMETHODCALLTYPE
    DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE
    DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(
        void* c, FLOAT x, FLOAT y, IDWriteInlineObject* o, BOOL sideways, BOOL rtl,
        IUnknown* cached) override {
        return o->Draw(c, this, x, y, sideways, rtl, cached);
    }
};
static bool initializeDirectWrite() {
    if (textFactory)
        return true;
    using Microsoft::WRL::ComPtr;
    ComPtr<IDWriteFactory> factory;
    ComPtr<IDWriteGdiInterop> bitmapInterop;
    ComPtr<IDWriteRenderingParams> glyphRenderingParams;
    HRESULT hr = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(factory.GetAddressOf()));
    if (FAILED(hr))
        return false;
    if (FAILED(factory->GetGdiInterop(bitmapInterop.GetAddressOf())) ||
        FAILED(factory->CreateRenderingParams(glyphRenderingParams.GetAddressOf())))
        return false;
    // Publish the factory only after all resources are ready so a failed attempt can retry.
    gdi = bitmapInterop.Detach();
    renderingParams = glyphRenderingParams.Detach();
    textFactory = factory.Detach();
    return true;
}
TextLayout* findTextLayout(void* font, const Text* text, int width, int truncate) {
    if (!initializeDirectWrite())
        return nullptr;
    float fontSize = layout::font::readEmSize(font);
    if (!(fontSize >= minimumFontSize && fontSize <= maximumFontSize))
        return nullptr;
    LayoutKey key{fontSize, width, truncate, std::string(text->data, text->size)};
    auto it = textLayouts.find(key);
    if (it != textLayouts.end()) {
        it->second->lastUse = ++accessCounter;
        return it->second.get();
    }
    if (textLayouts.size() >= settings.textLayoutLimit) {
        auto victim = std::min_element(
            textLayouts.begin(), textLayouts.end(), [](const auto& a, const auto& b) {
                return a.second->lastUse < b.second->lastUse;
            });
        textLayouts.erase(victim);
    }
    auto cached = std::make_unique<TextLayout>();
    cached->text = fromUtf8(text->data, (int)text->size);
    cached->lastUse = ++accessCounter;
    IDWriteTextFormat* format = nullptr;
    HRESULT hr = textFactory->CreateTextFormat(
        settings.fontFamily.c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, fontSize, L"en-us", &format);
    if (FAILED(hr))
        return nullptr;
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    if (width > 0 && truncate == ellipsisTruncation) {
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        IDWriteInlineObject* sign = nullptr;
        textFactory->CreateEllipsisTrimmingSign(format, &sign);
        format->SetTrimming(&trim, sign);
        if (sign)
            sign->Release();
    }
    hr = textFactory->CreateTextLayout(
        cached->text.data(), (UINT32)cached->text.size(), format,
        width > 0 ? (FLOAT)width : unboundedLayoutWidth, singleLineLayoutHeight, &cached->layout);
    format->Release();
    if (FAILED(hr))
        return nullptr;
    cached->layout->GetMetrics(&cached->metrics);
    UINT32 count = 0;
    cached->layout->GetLineMetrics(nullptr, 0, &count);
    std::vector<DWRITE_LINE_METRICS> lines(count);
    if (count && SUCCEEDED(cached->layout->GetLineMetrics(lines.data(), count, &count)))
        cached->baseline = lines[0].baseline;
    auto result = cached.get();
    textLayouts.emplace(std::move(key), std::move(cached));
    return result;
}

static void recycle(BitmapSlot* slot) {
    if (slot->owner) {
        slot->owner->bitmap = nullptr;
        slot->owner = nullptr;
    }
    cachedBitmapBytes -= slot->pixels.size();
    std::vector<unsigned char>().swap(slot->pixels);
    slot->texture = Texture{};
}
static void trimBitmapCache(size_t bytesNeeded) {
    // Keep images referenced by the current draw list, even above the cache target.
    while (bytesNeeded + cachedBitmapBytes > settings.bitmapCacheBytes) {
        BitmapSlot* victim = nullptr;
        for (auto& slot : bitmapSlots)
            if (!slot->pixels.empty() && slot->lastFrame < runtime.presentedFrames.load() &&
                (!victim || slot->lastUse < victim->lastUse))
                victim = slot.get();
        if (!victim)
            break;
        recycle(victim);
    }
}

// Turn a layout into a monochrome texture once, then reuse it on later draws.
static bool rasterizeText(TextLayout* cached, int maximum) {
    if (cached->bitmap) {
        cached->bitmap->lastFrame = runtime.presentedFrames.load();
        cached->bitmap->lastUse = ++accessCounter;
        return true;
    }
    unsigned width =
        static_cast<unsigned>(std::ceil(cached->metrics.widthIncludingTrailingWhitespace));
    if (maximum > 0)
        width = std::min(width, static_cast<unsigned>(maximum));
    width += bitmapPadding * 2;
    const auto height =
        static_cast<unsigned>(std::ceil(cached->metrics.height)) + bitmapPadding * 2;
    const auto bytes = static_cast<size_t>(width) * height;
    trimBitmapCache(bytes);

    Microsoft::WRL::ComPtr<IDWriteBitmapRenderTarget> target;
    if (FAILED(gdi->CreateBitmapRenderTarget(nullptr, width, height, target.GetAddressOf())))
        return false;
    target->SetPixelsPerDip(1);
    HDC dc = target->GetMemoryDC();
    PatBlt(dc, 0, 0, width, height, BLACKNESS);
    GlyphBitmapRenderer renderer(target.Get());
    HRESULT hr =
        cached->layout->Draw(nullptr, &renderer, (FLOAT)bitmapPadding, (FLOAT)bitmapPadding);
    if (FAILED(hr))
        return false;
    DIBSECTION dib{};
    if (!GetObjectW(GetCurrentObject(dc, OBJ_BITMAP), sizeof(dib), &dib) || !dib.dsBm.bmBits)
        return false;
    BitmapSlot* slot = nullptr;
    for (auto& candidate : bitmapSlots)
        if (candidate->pixels.empty()) {
            slot = candidate.get();
            break;
        }
    if (!slot) {
        bitmapSlots.push_back(std::make_unique<BitmapSlot>());
        slot = bitmapSlots.back().get();
    }
    slot->pixels.resize(bytes);
    auto source = (unsigned char*)dib.dsBm.bmBits;
    bool bottomUp = dib.dsBmih.biHeight > 0;
    unsigned pitch = (unsigned)dib.dsBm.bmWidthBytes;
    // FilePilot's native texture path uses bottom-origin rows.
    for (unsigned y = 0; y < height; y++) {
        auto row = source + (bottomUp ? y : height - 1 - y) * pitch;
        for (unsigned x = 0; x < width; x++) {
            auto pixel = row + x * 4;
            slot->pixels[y * width + x] =
                (unsigned char)(((unsigned)pixel[0] + pixel[1] + pixel[2]) / 3);
        }
    }
    slot->texture.pixels = slot->pixels.data();
    slot->texture.width = width;
    slot->texture.height = height;
    // File Pilot groups adjacent quads by texture identity before upload. Unique
    // temporary keys keep unrelated images apart until File Pilot assigns its own keys.
    slot->texture.opaqueResource = (uintptr_t)slot;
    slot->texture.opaqueGeneration = pendingTextTextureTag | ++pendingTextureVersion;
    slot->owner = cached;
    slot->lastFrame = runtime.presentedFrames.load();
    slot->lastUse = ++accessCounter;
    cached->bitmap = slot;
    cachedBitmapBytes += bytes;
    return true;
}
static bool drawUnicodeText(
    void* font, const Rect* rect, const Text* text, const Color* color, const TextStyle* style) {
    try {
        std::lock_guard<std::mutex> guard(textMutex);
        int available = rect->right - rect->left;
        if (available <= 0)
            return true;
        int trimming = style ? style->truncate : 0;
        TextLayout* cached = findTextLayout(font, text, available, trimming);
        if (!cached || !rasterizeText(cached, available)) {
            return false;
        }
        paintEditorSelection(font, rect, text, color, style);
        auto [ascent, height] = layout::font::readVerticalMetrics(font);
        if (height < 1) {
            height = cached->metrics.height;
            ascent = cached->baseline;
        }
        float visibleWidth =
            std::min(cached->metrics.widthIncludingTrailingWhitespace, (float)available);
        float horizontalAlignment = style ? style->horizontalAlignment : 0,
              verticalAlignment = style ? style->verticalAlignment : 0;
        int x = (int)std::floor(rect->left + horizontalAlignment * (available - visibleWidth)) -
                bitmapPadding;
        int y = (int)std::floor(
                    rect->top + verticalAlignment * ((rect->bottom - rect->top) - height) + ascent -
                    cached->baseline) -
                bitmapPadding;
        auto& texture = cached->bitmap->texture;
        Rect output{x, y, x + (int)texture.width, y + (int)texture.height};
        QuadPaint paint;
        paint.color = *color;
        auto submit = reinterpret_cast<SubmitQuadFn>(
            runtime.imageBase + runtime.rendererSymbols.functions[discovery::quadIndex].rva);
        submit(&output, &texture, &paint);
        return true;
    } catch (...) {
        return false;
    }
}

static bool
measureUnicodeText(void* font, const Text* text, int maximum, Text* fitted, uint64_t& result) {
    try {
        std::lock_guard<std::mutex> guard(textMutex);
        TextLayout* cached = findTextLayout(font, text);
        if (!cached)
            return false;
        float width = cached->metrics.widthIncludingTrailingWhitespace;
        *fitted = *text;
        if (maximum >= 0 && width > maximum) {
            // Choose a boundary in the shaped text, then report its length in UTF-8 bytes.
            UINT32 count = 0;
            cached->layout->GetClusterMetrics(nullptr, 0, &count);
            std::vector<DWRITE_CLUSTER_METRICS> clusters(count);
            cached->layout->GetClusterMetrics(clusters.data(), count, &count);
            float sum = 0;
            UINT32 position = 0;
            for (auto& c : clusters) {
                sum += c.width;
                position += c.length;
                if (sum > maximum)
                    break;
            }
            width = sum;
            position = std::min(position, (UINT32)cached->text.size());
            int length = WideCharToMultiByte(
                CP_UTF8, 0, cached->text.data(), position, nullptr, 0, nullptr, nullptr);
            fitted->size = length;
        }
        float height = layout::font::readVerticalMetrics(font).height;
        if (height < 1)
            height = cached->metrics.height;
        result = packTextSize(
            static_cast<uint32_t>(std::ceil(width)), static_cast<uint32_t>(std::ceil(height)));
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace fp
