#include "compatibility.h"
#include "binary_layout.h"
#include "patterns/compatibility_profiles.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <string_view>
#include <utility>
#include <vector>
#include <wincrypt.h>

namespace discovery {
struct Image {
    const unsigned char* bytes;
    size_t size;
    const IMAGE_NT_HEADERS64* nt = nullptr;
    bool readHeaders() {
        if (size < sizeof(IMAGE_DOS_HEADER) || size < sizeof(IMAGE_NT_HEADERS64))
            return false;
        auto dos = (const IMAGE_DOS_HEADER*)bytes;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 ||
            size_t(dos->e_lfanew) > size - sizeof(IMAGE_NT_HEADERS64))
            return false;
        nt = (const IMAGE_NT_HEADERS64*)(bytes + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE ||
            nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
            nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            nt->OptionalHeader.SizeOfImage > size)
            return false;
        auto sections = IMAGE_FIRST_SECTION(nt);
        return (const unsigned char*)(sections + nt->FileHeader.NumberOfSections) <= bytes + size;
    }
    bool inside(uint64_t rva, size_t length) const {
        return rva <= size && length <= size - rva;
    }
    bool inSection(uint64_t rva, size_t length, DWORD flags) const {
        if (!inside(rva, length))
            return false;
        auto sections = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++) {
            const auto& section = sections[i];
            uint64_t end = uint64_t(section.VirtualAddress) + section.Misc.VirtualSize;
            if ((section.Characteristics & flags) == flags && rva >= section.VirtualAddress &&
                rva + length <= end)
                return true;
        }
        return false;
    }
    // x64 relative references store a four-byte displacement from the end of the instruction.
    bool readTarget(uint32_t function, size_t instructionEnd, uint32_t& target) const {
        const uint64_t end = uint64_t(function) + instructionEnd;
        if (instructionEnd < sizeof(int32_t) || end > size)
            return false;
        int32_t displacement;
        memcpy(&displacement, bytes + end - sizeof(displacement), sizeof(displacement));
        const auto value = static_cast<int64_t>(end) + displacement;
        if (value < 0 || uint64_t(value) >= size)
            return false;
        target = (uint32_t)value;
        return true;
    }
};

struct GlyphRange {
    uint32_t first, last;
};

} // namespace discovery

namespace editorDiscovery {
static bool resolveEditor(
    const discovery::Image& image, const discovery::Result& renderer, const EditorProfile& profile,
    Result& editor);
}

namespace discovery {

template <size_t N> static constexpr bool validRules(const std::array<const Rule*, N>& rules) {
    for (size_t function = 0; function < N; ++function) {
        const auto& rule = *rules[function];
        if (rule.functionIndex != function || rule.signature.empty() ||
            rule.signature.size() > rule.bytesToHash || rule.hookBytes > rule.bytesToHash ||
            !rule.acceptedHashes.size())
            return false;
        for (auto hash : rule.acceptedHashes)
            if (hash.size() != 64 ||
                hash.find_first_not_of("0123456789abcdef") != std::string_view::npos)
                return false;
        for (size_t offset : rule.addressOffsets)
            if (offset + sizeof(int32_t) > rule.bytesToHash)
                return false;
    }
    return true;
}

static_assert(
    [] {
        for (const auto& profile : compatibilityProfiles)
            if (!validRules(profile.renderer.rules()) || !validRules(profile.editor.rules()))
                return false;
        return true;
    }(),
    "Each profile needs one valid rule per function");

static std::string sha256(const BYTE* bytes, DWORD size) {
    BYTE digest[32];
    DWORD length = sizeof(digest);
    if (!CryptHashCertificate2(L"SHA256", 0, nullptr, bytes, size, digest, &length))
        return {};
    constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    for (BYTE byte : digest) {
        hex += digits[byte >> 4];
        hex += digits[byte & 15];
    }
    return hex;
}

static bool resolveRule(
    const Image& image, const Rule& rule, fp::FunctionMatch& function, std::string& failure) {
    auto sections = IMAGE_FIRST_SECTION(image.nt);

    const unsigned char* match = nullptr;
    for (unsigned i = 0; i < image.nt->FileHeader.NumberOfSections; i++) {
        auto& section = sections[i];
        size_t length = section.Misc.VirtualSize;
        if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE) ||
            !image.inside(section.VirtualAddress, length) || length < rule.signature.size())
            continue;
        const auto* begin = image.bytes + section.VirtualAddress;
        const auto* cursor = begin;
        const auto* last = begin + length - rule.signature.size();
        while (cursor <= last) {
            cursor = (const unsigned char*)memchr(
                cursor, (unsigned char)rule.signature[0], size_t(last - cursor) + 1);
            if (!cursor)
                break;
            if (!memcmp(cursor, rule.signature.data(), rule.signature.size())) {
                if (match) {
                    failure = std::string(rule.name) + ": ambiguous signature";
                    return false;
                }
                match = cursor;
            }
            cursor++;
        }
    }
    if (!match) {
        failure = std::string(rule.name) + ": missing signature";
        return false;
    }
    const auto found = static_cast<uint32_t>(match - image.bytes);
    if (!image.inSection(found, rule.bytesToHash, IMAGE_SCN_MEM_EXECUTE)) {
        failure = std::string(rule.name) + ": body outside executable section";
        return false;
    }
    // Addresses can move between builds even if the rest of the instructions match.
    std::vector<BYTE> body(match, match + rule.bytesToHash);
    for (size_t offset : rule.addressOffsets)
        memset(body.data() + offset, 0, sizeof(int32_t));
    const auto hash = sha256(body.data(), static_cast<DWORD>(body.size()));
    if (std::find(rule.acceptedHashes.begin(), rule.acceptedHashes.end(), hash) ==
        rule.acceptedHashes.end()) {
        failure = std::string(rule.name) + ": unexpected instructions";
        return false;
    }
    function = {found, rule.hookBytes};
    return true;
}

template <size_t N>
static bool resolveRules(
    const Image& image, const std::array<const Rule*, N>& rules,
    std::array<fp::FunctionMatch, N>& functions, std::string& failure) {
    for (const auto* rule : rules)
        if (!resolveRule(image, *rule, functions[rule->functionIndex], failure))
            return false;
    return true;
}

static bool
pointsTo(const Image& image, uint32_t function, size_t instructionEnd, uint32_t expected) {
    uint32_t target;
    return image.readTarget(function, instructionEnd, target) && target == expected;
}

static bool resolveRenderer(const Image& image, const RendererProfile& profile, Result& out) {
    out = Result{};
    auto fail = [&](const std::string& reason) {
        out.failure = reason;
        return false;
    };
    if (!resolveRules(image, profile.rules(), out.functions, out.failure))
        return false;

    const auto measure = out.functions[measureIndex].rva;
    if (!pointsTo(
            image, measure, profile.measure.decoderCallEnd, out.functions[utf8DecoderIndex].rva) ||
        !pointsTo(
            image, measure, profile.measure.glyphCallEnd, out.functions[glyphLookupIndex].rva))
        return fail("measure: incompatible call target");

    for (const auto* caller : {&profile.draw, &profile.textureSubmit, &profile.frameRetirement}) {
        for (const auto& call : caller->calls) {
            if (!pointsTo(
                    image, out.functions[caller->rule.functionIndex].rva, call.returnOffset,
                    out.functions[call.callee].rva))
                return fail(std::string(caller->rule.name) + ": incompatible call target");
        }
    }
    const auto decoder = out.functions[utf8DecoderIndex].rva;
    const auto matchesDecoderTable = [&](size_t operandOffset, const uint8_t* expected,
                                         size_t bytes) {
        const uint64_t operand = uint64_t(decoder) + operandOffset;
        uint32_t tableAddress;
        if (!image.inside(operand, sizeof(tableAddress)))
            return false;
        memcpy(&tableAddress, image.bytes + operand, sizeof(tableAddress));
        return image.inSection(tableAddress, bytes, IMAGE_SCN_MEM_READ) &&
               memcmp(image.bytes + tableAddress, expected, bytes) == 0;
    };
    if (!matchesDecoderTable(
            profile.decoder.firstByteTableOperand, firstByteClasses.data(),
            firstByteClasses.size()) ||
        !matchesDecoderTable(
            profile.decoder.secondByteTableOperand, secondByteLimits, sizeof(secondByteLimits)))
        return fail("incompatible UTF-8 decoding tables");
    uint32_t begin, end;
    const auto glyphLookup = out.functions[glyphLookupIndex].rva;
    if (!image.readTarget(glyphLookup, profile.glyphLookup.glyphRangeBegin, begin) ||
        !image.readTarget(glyphLookup, profile.glyphLookup.glyphRangeEnd, end) || end <= begin ||
        end - begin != fp::layout::font::glyphRangeCount * sizeof(GlyphRange) ||
        !image.inSection(begin, end - begin, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE))
        return fail("incompatible glyph range references");
    auto ranges = reinterpret_cast<const GlyphRange*>(image.bytes + begin);
    for (size_t i = 0; i < fp::layout::font::glyphRangeCount; i++)
        if (ranges[i].first > ranges[i].last || ranges[i].last > fp::layout::maxCodePoint)
            return fail("invalid glyph range bounds");
    return true;
}

bool resolve(const void* module, size_t size, Result& renderer, editorDiscovery::Result& editor) {
    renderer = {};
    editor = {};
    Image image{static_cast<const unsigned char*>(module), size};
    if (!image.readHeaders()) {
        renderer.failure = "invalid PE image";
        return false;
    }

    for (const auto& profile : compatibilityProfiles) {
        Result candidateRenderer;
        if (!resolveRenderer(image, profile.renderer, candidateRenderer)) {
            if (renderer.failure.empty())
                renderer.failure = std::move(candidateRenderer.failure);
            continue;
        }

        editorDiscovery::Result candidateEditor;
        if (editorDiscovery::resolveEditor(
                image, candidateRenderer, profile.editor, candidateEditor)) {
            renderer = std::move(candidateRenderer);
            editor = std::move(candidateEditor);
            return true;
        }
        if (editor.failure.empty())
            editor.failure = std::move(candidateEditor.failure);
    }
    return false;
}
} // namespace discovery

namespace editorDiscovery {
using discovery::Image;

using discovery::pointsTo;

static const char* checkEditorCalls(
    const Image& image, const Result& editor, const discovery::Result& renderer,
    const EditorProfile& profile) {
    const auto& edit = editor.functions;
    const auto& render = renderer.functions;
    const auto glyph = render[discovery::glyphLookupIndex].rva;
    if (!pointsTo(image, edit[clickIndex].rva, editor.calls.clickGlyph, glyph) ||
        !pointsTo(image, edit[dragIndex].rva, editor.calls.dragGlyph, glyph))
        return "mouse handler calls unexpected glyph lookup";
    if (!pointsTo(
            image, edit[clickIndex].rva, editor.calls.clickCursorEvent, edit[emitIndex].rva) ||
        !pointsTo(image, edit[dragIndex].rva, editor.calls.dragCursorEvent, edit[emitIndex].rva))
        return "mouse handler calls unexpected cursor event function";
    if (!pointsTo(
            image, edit[clickIndex].rva, profile.click.propertyCallEnd, edit[propertyIndex].rva))
        return "unexpected click property lookup";
    if (!pointsTo(
            image, edit[editorIndex].rva, editor.calls.measureCaret,
            render[discovery::measureIndex].rva) ||
        !pointsTo(
            image, edit[editorIndex].rva, editor.calls.measureScrollAnchor,
            render[discovery::measureIndex].rva))
        return "unexpected caret or scroll measurement";
    if (!pointsTo(image, edit[editorIndex].rva, editor.calls.createText, edit[createIndex].rva) ||
        !pointsTo(image, edit[editorIndex].rva, editor.calls.createCaret, edit[createIndex].rva) ||
        !pointsTo(
            image, edit[editorIndex].rva, editor.calls.createSelection, edit[createIndex].rva) ||
        !pointsTo(
            image, edit[editorIndex].rva, editor.calls.createSelectionAnimation,
            edit[createIndex].rva))
        return "unexpected editor node creation";
    if (!pointsTo(
            image, edit[commandIndex].rva, profile.command.previousCallEnd,
            edit[previousIndex].rva) ||
        !pointsTo(image, edit[commandIndex].rva, profile.command.nextCallEnd, edit[nextIndex].rva))
        return "unexpected cursor movement functions";
    if (!pointsTo(
            image, edit[paintIndex].rva, profile.paint.drawTextCallEnd,
            render[discovery::drawIndex].rva) ||
        !pointsTo(
            image, edit[paintIndex].rva, profile.paint.drawQuadCallEnd,
            render[discovery::quadIndex].rva))
        return "unexpected editor paint functions";
    return nullptr;
}

static const char*
findEditorState(const Image& image, Result& editor, const EditorProfile& profile) {
    const auto& functions = editor.functions;
    if (!image.readTarget(
            functions[clickIndex].rva, profile.click.uiReferenceEnd, editor.uiGlobal) ||
        !image.inSection(editor.uiGlobal, sizeof(void*), IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE))
        return "invalid UI state reference";
    if (!pointsTo(
            image, functions[editorIndex].rva, profile.build.uiReferenceEnd, editor.uiGlobal) ||
        !pointsTo(
            image, functions[createIndex].rva, profile.create.uiReferenceEnd, editor.uiGlobal) ||
        !pointsTo(
            image, functions[propertyIndex].rva, profile.property.uiReferenceEnd, editor.uiGlobal))
        return "inconsistent UI state references";

    constexpr auto& suffix = fp::layout::input::scrollKeySuffix;
    if (!image.readTarget(
            functions[clickIndex].rva, profile.click.scrollSuffixReferenceEnd,
            editor.mouseSuffix) ||
        !image.inSection(editor.mouseSuffix, sizeof(suffix) - 1, IMAGE_SCN_MEM_READ) ||
        memcmp(image.bytes + editor.mouseSuffix, suffix, sizeof(suffix) - 1))
        return "incompatible textbox key suffix";
    return nullptr;
}

// Each editor command ID indexes a table of code destinations inside File Pilot.
static const char*
checkCommandTable(const Image& image, uint32_t command, const CommandPattern& pattern) {
    uint32_t table = 0;
    const uint64_t operand = uint64_t(command) + pattern.tableAddressOperand;
    if (!image.inside(operand, sizeof(table)))
        return "invalid command table reference";
    memcpy(&table, image.bytes + operand, sizeof(table));
    if (!image.inSection(table, sizeof(pattern.targets), IMAGE_SCN_MEM_READ))
        return "invalid command table";
    for (size_t i = 0; i < std::size(pattern.targets); ++i) {
        uint32_t destination;
        memcpy(&destination, image.bytes + table + i * sizeof(destination), sizeof(destination));
        if (destination != command + pattern.targets[i])
            return "incompatible command table";
    }
    return nullptr;
}

static bool resolveEditor(
    const Image& image, const discovery::Result& renderer, const EditorProfile& profile,
    Result& editor) {
    auto& calls = editor.calls;
    calls.clickGlyph = profile.click.glyphCallEnd;
    calls.dragGlyph = profile.drag.glyphCallEnd;
    calls.clickCursorEvent = profile.click.cursorEventCallEnd;
    calls.dragCursorEvent = profile.drag.cursorEventCallEnd;
    calls.measureCaret = profile.build.measureCaret;
    calls.measureScrollAnchor = profile.build.measureScrollAnchor;
    calls.createText = profile.build.createText;
    calls.createSelection = profile.build.createSelection;
    calls.createSelectionAnimation = profile.build.createSelectionAnimation;
    calls.createCaret = profile.build.createCaret;
    if (!discovery::resolveRules(image, profile.rules(), editor.functions, editor.failure))
        return false;
    const char* failure = checkEditorCalls(image, editor, renderer, profile);
    if (!failure)
        failure = findEditorState(image, editor, profile);
    if (!failure)
        failure = checkCommandTable(image, editor.functions[commandIndex].rva, profile.command);
    if (failure)
        editor.failure = failure;
    return !failure;
}
} // namespace editorDiscovery
