#pragma once

#include "native.h"

namespace fp::layout {

// File Pilot's private record layout shared by the verified profiles.
// The signatures check the routines that use it. A changed record layout
// also requires reviewing the code that reads or writes its fields.
namespace font {
constexpr size_t ascent = 0x00;
constexpr size_t descent = 0x04;
constexpr size_t emSize = 0x1c;
constexpr unsigned glyphRangeCount = 17;

struct VerticalMetrics {
    float ascent;
    float height;
};

inline float readEmSize(void* font) {
    return nativeField<float>(font, emSize);
}

inline VerticalMetrics readVerticalMetrics(void* font) {
    const float baseline = nativeField<float>(font, ascent);
    return {baseline, baseline + nativeField<float>(font, descent)};
}
} // namespace font

namespace editor {
constexpr size_t text = 0x08;
// The caret and selection anchor are UTF-8 byte offsets in the native text.
constexpr size_t caret = 0x20;
constexpr size_t anchor = 0x22;
constexpr size_t nextState = 0x60;
} // namespace editor

namespace cursorEvent {
constexpr size_t bytePosition = 0x38;
} // namespace cursorEvent

namespace node {
constexpr size_t key = 0x08;
constexpr size_t flags = 0x20;
constexpr size_t text = 0x158;
constexpr size_t bounds = 0x290;
constexpr uint64_t backgroundAndBorder = 0x03;
} // namespace node

namespace scrollProperty {
constexpr size_t horizontalOffset = 0x208;
} // namespace scrollProperty

namespace input {
constexpr size_t mousePosition = 0x10;
constexpr size_t dragStartX = 0x80;
constexpr size_t dragStartScrollX = 0x88;
constexpr char scrollKeySuffix[] = "ScrollContents";
constexpr uintptr_t keyHashMultiplier = 33;
} // namespace input

constexpr size_t maxUtf8Bytes = 65536;
constexpr unsigned maxCodePoint = 0x10ffff;
constexpr unsigned privateUseBegin = 0xe000;
constexpr unsigned privateUseEnd = 0xf8ff;

} // namespace fp::layout
