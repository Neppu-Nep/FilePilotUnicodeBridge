#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstddef>
#include <cstdint>
#include <windows.h>

namespace fp {

// These records cross FilePilot's private ABI. Keep their field order and size.
struct Text {
    const char* data;
    uint64_t size;
};

struct Rect {
    int left, top, right, bottom;
};

struct Color {
    float red, green, blue, alpha;
};

struct TextStyle {
    float horizontalAlignment, verticalAlignment;
    uint16_t truncate, whitespace;
    unsigned char reserved[92];
};

// The last two fields identify texture resources owned by File Pilot.
struct Texture {
    unsigned char* pixels = nullptr;
    unsigned width = 0, height = 0;
    unsigned short slices = 1, mono = 1, kind = 2, reserved = 0;
    uint64_t opaqueResource = 0, opaqueGeneration = 0;
};

struct QuadPaint {
    Color color{};
    float reserved[15]{};
    float u0 = 0, v0 = 0, slice0 = 0.5f;
    float u1 = 1, v1 = 1, slice1 = 0.5f;
};

static_assert(sizeof(void*) == 8, "The patch requires a 64-bit build");
static_assert(sizeof(Text) == 16 && sizeof(Rect) == 16 && sizeof(Color) == 16);
static_assert(sizeof(TextStyle) == 104 && offsetof(TextStyle, truncate) == 8);
static_assert(sizeof(Texture) == 40 && offsetof(Texture, opaqueResource) == 24);
static_assert(sizeof(QuadPaint) == 100 && offsetof(QuadPaint, u0) == 19 * sizeof(float));

using DrawTextFn = void (*)(void*, void*, const Rect*, const Text*, const Color*, const TextStyle*);
using MeasureTextFn = uint64_t (*)(void*, const Text*, int, Text*);
using SubmitQuadFn = void (*)(const Rect*, void*, const void*);

// The native measurement function returns width and height in one 64-bit value.
constexpr uint64_t packTextSize(uint32_t width, uint32_t height) {
    return (static_cast<uint64_t>(height) << 32) | width;
}

template <typename T> T& nativeField(void* object, size_t offset) {
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(object) + offset);
}

} // namespace fp
