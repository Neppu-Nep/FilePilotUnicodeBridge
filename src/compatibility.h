#pragma once
#include "native.h"
#include <array>
#include <string>

namespace fp {
struct FunctionMatch {
    uint32_t rva = 0;
    size_t hookBytes = 0;
};
} // namespace fp

namespace discovery {
enum Function {
    measureIndex,
    drawIndex,
    quadIndex,
    utf8DecoderIndex,
    glyphLookupIndex,
    textureCreateIndex,
    textureSubmitIndex,
    textureTouchIndex,
    textureContainsIndex,
    textureCollectIndex,
    frameRetirementIndex,
    functionCount
};
struct Result {
    std::array<fp::FunctionMatch, functionCount> functions{};
    std::string failure;
};

} // namespace discovery

namespace editorDiscovery {
enum Function {
    previousIndex,
    nextIndex,
    editorIndex,
    clickIndex,
    dragIndex,
    commandIndex,
    emitIndex,
    createIndex,
    propertyIndex,
    paintIndex,
    functionCount
};
// Offsets of the instructions immediately after calls inside the native editor.
struct CallSites {
    size_t clickGlyph, dragGlyph;
    size_t clickCursorEvent, dragCursorEvent;
    size_t measureCaret, measureScrollAnchor;
    size_t createText, createSelection, createSelectionAnimation, createCaret;
};

struct Result {
    std::array<fp::FunctionMatch, functionCount> functions{};
    uint32_t uiGlobal = 0, mouseSuffix = 0;
    std::string failure;
    CallSites calls{};
};
} // namespace editorDiscovery

namespace discovery {
bool resolve(const void* module, size_t size, Result& renderer, editorDiscovery::Result& editor);
} // namespace discovery
