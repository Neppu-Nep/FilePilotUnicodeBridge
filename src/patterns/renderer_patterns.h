#pragma once

#include "pattern_rule.h"

namespace discovery {
using namespace std::string_view_literals;

// All instruction locations are byte offsets within the function that owns them.
// Call offsets point just past the call, where execution resumes.
struct CallTarget {
    Function callee;
    size_t returnOffset;
};

struct CallingPattern {
    Rule rule;
    std::initializer_list<CallTarget> calls;
};

struct MeasurePattern {
    Rule rule;
    size_t decoderCallEnd;
    size_t glyphCallEnd;
};

struct DecoderPattern {
    Rule rule;
    size_t firstByteTableOperand;
    size_t secondByteTableOperand;
};

struct GlyphLookupPattern {
    Rule rule;
    size_t glyphRangeBegin;
    size_t glyphRangeEnd;
};

inline constexpr MeasurePattern measureWithStackStores{
    {
        measureIndex,
        "measure",
        "\x4c\x89\x4c\x24\x20\x41\x54\x41\x55\x41\x57\x48\x81\xec\x80\x00"
        "\x00\x00\x0f\x10\x02\x4c\x8b\x62\x08\x45\x8b\xd0\x4c\x8b\xfa\x4c"
        "\x8b\xe9\x41\x0f\x11\x01\x4d\x85\xe4\x75\x10\x33\xc0\x48\x81\xc4"
        "\x80\x00\x00\x00\x41\x5f\x41\x5d\x41\x5c\xc3\x48\x89\x9c\x24\xa0"sv,
        512,
        {"268678e5ce8be697437e4ed26040165462fe08b365f9edd422121e6610291945"},
        {238, 271, 317, 406, 422, 452},
        18, // hookBytes
    },
    0x113, // decoderCallEnd
    0x141, // glyphCallEnd
};

inline constexpr MeasurePattern measureWithRegisterPushes{
    {
        measureIndex,
        "measure",
        "\x41\x54\x41\x55\x41\x57\x48\x83\xec\x70\x0f\x10\x02\x4c\x8b\x6a"
        "\x08\x4d\x8b\xe1\x45\x8b\xd8\x4c"sv,
        564,
        {"71cbe59264dbad205e1d87feb6b534c5633b3e462f782aa761c2c83edf3e278c"},
        {246, 271, 309, 459, 478, 507},
        17, // hookBytes
    },
    0x113, // decoderCallEnd
    0x139, // glyphCallEnd
};

inline constexpr Rule quadWithLongSignature{
    quadIndex,
    "quad",
    "\x48\x8b\xc4\x4c\x89\x40\x18\x55\x53\x41\x57\x48\x8d\xa8\x18\xff"
    "\xff\xff\x48\x81\xec\xd0\x01\x00\x00\x83\x7a\x08\x00\x48\x8b\xda"
    "\x4c\x8b\xf9\x0f\x84\x87\x08\x00\x00\x83\x7a\x0c\x00\x0f\x84\x7d"sv,
    2236,
    {"d4918b58977eb543d9e115741ab57231f9c22de46aef1c3b873b3ea14d60837a"},
    {
        54,  116, 123, 130, 166, 179, 256, 270, 286, 293,  311,  325,  341,  359,  385,  508,
        610, 703, 715, 723, 759, 776, 790, 804, 811, 1487, 1869, 2032, 2053, 2078, 2103,
    }};

inline constexpr Rule quadWithShortSignature{
    quadIndex,
    "quad",
    "\x48\x8b\xc4\x4c\x89\x40\x18\x55\x53\x41\x57\x48\x8d\xa8\x18\xff"
    "\xff\xff\x48\x81\xec\xd0\x01\x00"sv,
    2236,
    {"481495422696788294c2a05f549ee93073d2e8c59dcd00040842a028002979b9",
     "8d69558639e39cf9ed365df756933f4c3b07a4e130fd0b9e95480bdec09f38c0"},
    {
        54,  116, 123, 130, 166, 179, 256, 270, 286, 293,  311,  325,  341,  359,  385,
        510, 612, 705, 717, 761, 778, 792, 806, 813, 1487, 1869, 2032, 2053, 2078, 2103,
    }};

inline constexpr DecoderPattern decoderWithRbxAndRdiSaves{
    {utf8DecoderIndex,
     "utf8_decoder",
     "\x48\x89\x5c\x24\x08\x48\x89\x7c\x24\x10\x33\xc0\x49\x8b\xd8\x48"
     "\x8b\xfa\x4c\x8b\xd9\x41\xb9\xfd\xff\x00\x00\x48\x85\xd2\x74\x36"sv,
     327,
     {"56690f77d567a8cdb685e0e5a52411c5902fb1943f10df5357590206fd0dd692"},
     {39, 48, 135}},
    0x30, // firstByteTableOperand
    0x87, // secondByteTableOperand
};

inline constexpr DecoderPattern decoderWithRbxSave{
    {utf8DecoderIndex,
     "utf8Decoder",
     "\x48\x89\x5c\x24\x08\x33\xc0\x49\x8b\xd8\x4c\x8b\xd9\x41\xb9\xfd"
     "\xff\x00\x00\x48\x85\xd2\x74\x36"sv,
     305,
     {"9b32d7bee95d3b8b1da788d671299656e19cca191c0609933bd73d550b67da79"},
     {31, 40, 121}},
    0x28, // firstByteTableOperand
    0x79, // secondByteTableOperand
};

inline constexpr Rule textureCreateWithLongSignature{
    textureCreateIndex,
    "d3d_texture_create",
    "\x40\x55\x53\x56\x41\x55\x41\x56\x41\x57\x48\x8d\x6c\x24\xd1\x48"
    "\x81\xec\xc8\x00\x00\x00\x4c\x8b\xf1\xc7\x44\x24\x20\x10\x00\x00"sv,
    900,
    {"10b27576bd2a0afd03bdf692efabf1f43270010bdddc0b19dca9b92d96a68d25"},
    {36, 60, 288, 383, 500, 534, 618, 673, 739, 817, 841}};

inline constexpr Rule textureCreateWithShortSignature{
    textureCreateIndex,
    "d3dTextureCreate",
    "\x40\x55\x53\x56\x41\x55\x41\x56\x41\x57\x48\x8d\x6c\x24\xd1\x48"
    "\x81\xec\xc8\x00\x00\x00\x4c\x8b"sv,
    900,
    {"fcdbca724b907def670a6c121a481e45cbbdd51bb42cfa4c6625f1aae8f67cb6"},
    {36, 60, 288, 383, 500, 534, 618, 673, 739, 817, 841}};

// Draw a text run.
inline constexpr CallingPattern drawPattern{
    {
        drawIndex,
        "draw",
        "\x48\x8b\xc4\x4c\x89\x48\x20\x4c\x89\x40\x18\x48\x89\x50\x10\x55"
        "\x53\x56\x57\x41\x55\x41\x56\x41\x57\x48\x8d\xa8\x68\xfe\xff\xff"
        "\x48\x81\xec\x60\x02\x00\x00\x41\x0f\x10\x00\x45\x33\xff\x4d\x8b"
        "\xd1\x0f\x29\x78\x98\x4c\x8b\xca\x44\x0f\x29\x40\x88\x0f\x57\xff"sv,
        3365,
        {"1765089182b0cd1ddf04afc5f7cd6a651e6803f67e0d1b210bafd0eddd344e00"},
        {
            357,  376,  467,  574,  605,  708,  815,  845,  940,  1047, 1091, 1121, 1130,
            1142, 1151, 1160, 1324, 1505, 1721, 1834, 2853, 2996, 3008, 3048, 3088, 3245,
        },
        15, // hookBytes
    },
    {
        {glyphLookupIndex, 0x169},
        {utf8DecoderIndex, 0x530},
        {glyphLookupIndex, 0x5e5},
        {quadIndex, 0xcb1},
    }};

// Find the native glyph for a decoded character.
inline constexpr GlyphLookupPattern glyphLookupPattern{
    {
        glyphLookupIndex,
        "glyph_lookup",
        "\x89\x54\x24\x10\x55\x53\x56\x57\x41\x54\x41\x55\x41\x56\x41\x57"
        "\x48\x8d\x6c\x24\xb8\x48\x81\xec\x48\x01\x00\x00\x44\x0f\x29\x8c"
        "\x24\x00\x01\x00\x00\x4c\x8d\x81\x60\x06\x00\x00\x44\x0f\x29\x94"sv,
        1778,
        {"e6ec2d3abad4f8f964e03e76202741772386d0a832699d295465fc23f837cfe2"},
        {56, 96, 159, 171, 184, 193, 351, 826, 934, 1156, 1176, 1254, 1359},
        16, // hookBytes
    },
    0x3c, // glyphRangeBegin
    0x64, // glyphRangeEnd
};

// Upload a texture or reuse an existing cache entry.
inline constexpr CallingPattern d3dTextureSubmitPattern{
    {textureSubmitIndex,
     "d3d_texture_submit",
     "\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18\x48\x89\x74\x24\x20\x57"
     "\x48\x83\xec\x50\x4c\x8b\x49\x18"sv,
     679,
     {"785eeccdf8f6fdfac6e761c5b3082ce19f442f614c261a2fe98f4e20e3f040ea"},
     {
         31,
         145,
         163,
         184,
         191,
         216,
         223,
         262,
         326,
         350,
         386,
         457,
         489,
         579,
         586,
         610,
         648,
     }},
    {
        {textureContainsIndex, 0x95},
        {textureCreateIndex, 0xbc},
        {textureTouchIndex, 0xdc},
    }};

// Mark a cached texture as used.
inline constexpr Rule textureCacheTouchRule = {
    textureTouchIndex,
    "texture_cache_touch",
    "\x48\x8b\xc4\x44\x89\x40\x18\x48\x83\xec\x48\x41\x0f\x10\x41\x18"
    "\x48\x89\x58\x08\x49\x8b\xd9\x48\x89\x70\x20\x48\x8b\xf2\x48\x89"
    "\x78\xf8\x48\x8b\xf9\x4c\x89\x68\xe8\x4c\x8b\x6a\x18\x4c\x89\x70"
    "\xe0\x45\x33\xf6\x4c\x89\x78\xd8\x45\x8b\xd6\x66\x48\x0f\x7e\xc0"sv,
    564,
    {"f74d01e597d6c37ee10a6a4280d91231fb7e437d5cd2c4f7e27e9756ccf4b789"},
    {265, 364, 453, 514}};

// Find a texture by its cache key.
inline constexpr Rule textureCacheContainsRule = {
    textureContainsIndex,
    "texture_cache_contains",
    "\x0f\x10\x42\x18\x45\x33\xc9\x66\x48\x0f\x7e\xc0\x66\x0f\x73\xd8"
    "\x08\x4c\x6b\xc0\x21\x66\x48\x0f\x7e\xc0\x4c\x03\xc0\x48\x8b\x41"
    "\x08\x48\xff\xc8\x4c\x23\xc0\x48\x8b\x41\x18\x4a\x8b\x04\xc0\x48"
    "\x85\xc0\x74\x2c\x45\x85\xc9\x75\x27\x48\x8b\x4a\x18\x48\x39\x08"sv,
    100,
    {"dfa6f8d96e2aa82668cfb61a469d75f7750b8c327dc04762023f3e690b57f7f7"},
    {}};

// Release unused cache entries.
inline constexpr Rule textureCacheCollectRule = {
    textureCollectIndex,
    "texture_cache_collect",
    "\x4c\x8b\xdc\x45\x89\x4b\x20\x56\x41\x55\x41\x56\x48\x81\xec\xd0"
    "\x00\x00\x00\x33\xc0\x0f\x57\xc0\x0f\x11\x01\x48\x89\x41\x10\x4d"
    "\x8b\xe8\x41\x8b\xc1\x4c\x8b\xf2\x41\x2b\x40\x04\x48\x8b\xf1\x83"
    "\xf8\x05\x0f\x86\x47\x03\x00\x00\x4d\x89\x7b\xc8\x45\x33\xff\x45"sv,
    911,
    {"606a7298901812ff98e1e9857b948c36249d687ffa22104f345dc219f8c077bb"},
    {109, 131, 143, 152, 167, 182, 423, 531, 605, 619, 654, 676}};

// Submit pending textures and retire resources from finished frames.
inline constexpr CallingPattern d3dFrameRetirementPattern{
    {frameRetirementIndex,
     "d3d_frame_retirement",
     "\x48\x8b\xc4\x55\x41\x56\x41\x57\x48\x8d\x68\x88\x48\x81\xec\x60"
     "\x01\x00\x00\x83\x79\x44\x00\x44\x8b\xfa\x4c\x8b\xf1\x0f\x84\x38"
     "\x09\x00\x00\x83\x79\x48\x00\x0f\x84\x2e\x09\x00\x00\x48\x89\x58"
     "\x10\x48\x8d\x4c\x24\x30\x48\x89\x70\xe0\x45\x33\xc0\x48\x89\x78"sv,
     2408,
     {"5afe1c925722754f599a276e02c6a9270b8615a2b0fa062addb851b37f97fd9f"},
     {
         105,  133,  151,  165,  184,  274,  295,  336,  358,  369,  414,  421,  478,  500,
         521,  540,  554,  584,  656,  678,  699,  718,  732,  765,  772,  817,  847,  986,
         1006, 1073, 1143, 1193, 1232, 1274, 1308, 1371, 1437, 1473, 1545, 1563, 1642, 1688,
         1721, 1799, 1823, 2017, 2046, 2076, 2121, 2153, 2163, 2170, 2280, 2308,
     }},
    {
        {textureCollectIndex, 0xbc},
        {textureSubmitIndex, 0x7e5},
        {textureSubmitIndex, 0x8ec},
    }};

// The native decoder indexes this table with the first byte of a UTF-8 character.
// The low nibble classifies the byte. For multibyte characters the high nibble
// selects a pair of limits for the second byte.
inline constexpr auto firstByteClasses = [] {
    std::array<uint8_t, 256> classes{};
    for (unsigned byte = 0; byte < classes.size(); ++byte) {
        if (byte <= 0x7f)
            classes[byte] = 0xf0; // ASCII
        else if (byte <= 0xc1)
            classes[byte] = 0xf1; // Invalid leading byte
        else if (byte <= 0xdf)
            classes[byte] = 0x02; // Two-byte character
        else if (byte <= 0xef)
            classes[byte] = 0x03; // Three-byte character
        else if (byte <= 0xf4)
            classes[byte] = 0x04; // Four-byte character
        else
            classes[byte] = 0xf1; // Outside Unicode
    }
    // These lead bytes narrow the allowed second byte.
    classes[0xe0] = 0x13;
    classes[0xed] = 0x23;
    classes[0xf0] = 0x34;
    classes[0xf4] = 0x44;
    return classes;
}();

inline constexpr uint8_t secondByteLimits[] = {
    0x80, 0xbf, // Ordinary continuation byte
    0xa0, 0xbf, // After E0
    0x80, 0x9f, // After ED
    0x90, 0xbf, // After F0
    0x80, 0x8f, // After F4
};

struct RendererProfile {
    const MeasurePattern& measure;
    const CallingPattern& draw;
    const Rule& quad;
    const DecoderPattern& decoder;
    const GlyphLookupPattern& glyphLookup;
    const Rule& textureCreate;
    const CallingPattern& textureSubmit;
    const Rule& textureTouch;
    const Rule& textureContains;
    const Rule& textureCollect;
    const CallingPattern& frameRetirement;

    constexpr std::array<const Rule*, functionCount> rules() const {
        return {&measure.rule,       &draw.rule,           &quad,
                &decoder.rule,       &glyphLookup.rule,    &textureCreate,
                &textureSubmit.rule, &textureTouch,        &textureContains,
                &textureCollect,     &frameRetirement.rule};
    }
};

inline constexpr RendererProfile rendererWithMeasureStackStores{
    measureWithStackStores,    drawPattern,
    quadWithLongSignature,     decoderWithRbxAndRdiSaves,
    glyphLookupPattern,        textureCreateWithLongSignature,
    d3dTextureSubmitPattern,   textureCacheTouchRule,
    textureCacheContainsRule,  textureCacheCollectRule,
    d3dFrameRetirementPattern,
};

inline constexpr RendererProfile rendererWithMeasureRegisterPushes{
    measureWithRegisterPushes, drawPattern,
    quadWithShortSignature,    decoderWithRbxSave,
    glyphLookupPattern,        textureCreateWithShortSignature,
    d3dTextureSubmitPattern,   textureCacheTouchRule,
    textureCacheContainsRule,  textureCacheCollectRule,
    d3dFrameRetirementPattern,
};

} // namespace discovery
