#pragma once

#include "pattern_rule.h"

namespace editorDiscovery {
using namespace std::string_view_literals;

using discovery::Rule;

// Call and reference offsets point immediately after the instruction.
struct BuildEditorPattern {
    Rule rule;
    size_t measureCaret;
    size_t measureScrollAnchor;
    size_t createText;
    size_t createSelection;
    size_t createSelectionAnimation;
    size_t createCaret;
    size_t uiReferenceEnd;
};

struct ClickPattern {
    Rule rule;
    size_t glyphCallEnd;
    size_t cursorEventCallEnd;
    size_t propertyCallEnd;
    size_t uiReferenceEnd;
    size_t scrollSuffixReferenceEnd;
};

struct DragPattern {
    Rule rule;
    size_t glyphCallEnd;
    size_t cursorEventCallEnd;
};

using CommandTargets = uint32_t[25];

struct CommandPattern {
    Rule rule;
    size_t previousCallEnd;
    size_t nextCallEnd;
    size_t tableAddressOperand;
    CommandTargets targets; // Destination offsets indexed by native command ID.
};

struct UiReferencePattern {
    Rule rule;
    size_t uiReferenceEnd;
};

struct PaintPattern {
    Rule rule;
    size_t drawTextCallEnd;
    size_t drawQuadCallEnd;
};

// The build routines use the same interface. Their checksum prefixes distinguish them.
inline constexpr BuildEditorPattern buildEditorC1c5422f{
    {
        editorIndex,
        "editor",
        "\x48\x8b\xc4\x48\x89\x58\x08\x4c\x89\x48\x20\x4c\x89\x40\x18\x48"
        "\x89\x50\x10\x55\x56\x57\x41\x54\x41\x55\x41\x56\x41\x57\x48\x8d"sv,
        5817,
        {"c1c5422fa643c9a57e1f5b53e2ae2c9fa2e9779907e83e22baf669b0f8619729"},
        {
            128,  218,  225,  232,  313,  359,  368,  377,  386,  395,  404,  419,  461,  483,
            560,  626,  669,  716,  805,  832,  839,  914,  963,  1021, 1063, 1091, 1163, 1223,
            1277, 1553, 1645, 1748, 1793, 1864, 1932, 1977, 2046, 2080, 2131, 2288, 2295, 2367,
            2427, 2481, 2488, 2561, 2614, 2674, 2713, 2749, 2756, 2833, 2936, 3123, 3136, 3151,
            3167, 3225, 3241, 3248, 3261, 3284, 3291, 3356, 3424, 3507, 3571, 3578, 3620, 3760,
            3828, 3911, 3964, 4052, 4131, 4203, 4272, 4344, 4416, 4485, 4563, 4581, 4615, 4626,
            4663, 4670, 4697, 4712, 4728, 4738, 4902, 4957, 4964, 5028, 5100, 5182, 5235, 5323,
            5330, 5381, 5571, 5578, 5637, 5697, 5704,
        },
        15, // hookBytes
    },
    0xa76,  // measureCaret
    0x1027, // measureScrollAnchor
    0x501,  // createText
    0x120b, // createSelection
    0x14cf, // createSelectionAnimation
    0xfd8,  // createCaret
    0x84,   // uiReferenceEnd
};

inline constexpr BuildEditorPattern buildEditorC22e7cd4{
    {
        editorIndex,
        "editor",
        "\x48\x8b\xc4\x48\x89\x58\x08\x4c\x89\x48\x20\x4c\x89\x40\x18\x48"
        "\x89\x50\x10\x55\x56\x57\x41\x54"sv,
        5807,
        {"c22e7cd4df0e5a67949c2e391ef87ca94b36be26d805039cc4b71b2ee2cd5951"},
        {
            128,  218,  225,  232,  313,  359,  368,  377,  386,  395,  404,  419,  461,
            483,  560,  626,  669,  716,  805,  832,  839,  914,  963,  1021, 1063, 1091,
            1163, 1223, 1277, 1553, 1645, 1748, 1793, 1864, 1932, 1977, 2046, 2080, 2131,
            2288, 2295, 2367, 2427, 2481, 2488, 2561, 2614, 2674, 2713, 2749, 2756, 2833,
            2936, 3126, 3141, 3157, 3215, 3231, 3238, 3251, 3274, 3281, 3346, 3414, 3497,
            3561, 3568, 3610, 3750, 3818, 3901, 3954, 4042, 4121, 4193, 4262, 4334, 4406,
            4475, 4560, 4581, 4615, 4626, 4680, 4695, 4711, 4816, 4885, 4940, 4947, 5011,
            5083, 5165, 5218, 5306, 5313, 5329, 5371, 5561, 5568, 5627, 5687, 5694,
        },
        15, // hookBytes
    },
    0xa76,  // measureCaret
    0x101d, // measureScrollAnchor
    0x501,  // createText
    0x120b, // createSelection
    0x14be, // createSelectionAnimation
    0xfce,  // createCaret
    0x84,   // uiReferenceEnd
};

inline constexpr ClickPattern clickWithStackAllocation{
    {
        clickIndex,
        "click",
        "\x48\x8b\xc4\x4c\x89\x48\x20\x4c\x89\x40\x18\x48\x89\x48\x08\x53"
        "\x55\x56\x57\x48\x81\xec\x08\x01\x00\x00\x48\x8b\x5a\x08\x48\x8d"sv,
        765,
        {"31f6974430d59f8dc34ac5067e9c131ef61b3f9af0a955b055e269958deb7c19"},
        {33, 111, 118, 217, 227, 365, 384, 412, 548, 606, 625, 641, 732},
        15, // hookBytes
    },
    0x1a0, // glyphCallEnd
    0x2e0, // cursorEventCallEnd
    0x73,  // propertyCallEnd
    0x7a,  // uiReferenceEnd
    0x25,  // scrollSuffixReferenceEnd
};

inline constexpr ClickPattern clickSavingR12AndR13{
    {
        clickIndex,
        "click",
        "\x48\x8b\xc4\x4c\x89\x48\x20\x4c\x89\x40\x18\x48\x89\x48\x08\x53"
        "\x55\x56\x57\x41\x54\x41\x55\x41"sv,
        753,
        {"d058abf8356e2b70a9aaa373503fda9ad045de193a3e8071f4a5457da568292a"},
        {41, 110, 117, 211, 221, 367, 405, 584, 603, 619, 710},
        15, // hookBytes
    },
    0x199, // glyphCallEnd
    0x2ca, // cursorEventCallEnd
    0x72,  // propertyCallEnd
    0x79,  // uiReferenceEnd
    0x2d,  // scrollSuffixReferenceEnd
};

inline constexpr DragPattern dragSavingR15{
    {
        dragIndex,
        "drag",
        "\x48\x8b\xc4\x4c\x89\x48\x20\x48\x89\x50\x10\x48\x89\x48\x08\x55"
        "\x53\x56\x57\x41\x55\x41\x56\x48\x8d\x68\xb8\x48\x81\xec\x18\x01"sv,
        1135,
        {"b357a5230cef8b5a1d262d23b34f0893fdab6a941e305feeb7138e753571402d"},
        {
            73,  84,  132, 150, 182, 225, 267, 290,  311,  388,
            395, 744, 766, 787, 946, 975, 990, 1006, 1086,
        },
        15, // hookBytes
    },
    0x317, // glyphCallEnd
    0x442, // cursorEventCallEnd
};

inline constexpr DragPattern dragSavingR12{
    {
        dragIndex,
        "drag",
        "\x48\x8b\xc4\x4c\x89\x48\x20\x48\x89\x50\x10\x48\x89\x48\x08\x55"
        "\x53\x56\x57\x41\x54\x41\x56\x48"sv,
        1099,
        {"c727d5faef33a1e813bac1b1480daf5d79835449ca67dfe626841243c04af55a"},
        {
            72,
            83,
            131,
            149,
            180,
            223,
            252,
            275,
            353,
            360,
            702,
            725,
            929,
            952,
            968,
            1043,
        },
        15, // hookBytes
    },
    0x2d9, // glyphCallEnd
    0x417, // cursorEventCallEnd
};

inline constexpr CommandPattern commandsWithSharedCaseAt7ca{
    {
        commandIndex,
        "command",
        "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x48\x89\x7c\x24\x20\x44"
        "\x89\x44\x24\x18\x55\x41\x54\x41\x55\x41\x56\x41\x57\x48\x8d\x6c"sv,
        3195,
        {"56f16d921e82a22f2c86cccdf61dac066a27ba751d4fef3104536233869dce64"},
        {
            44,   105,  113,  161,  194,  208,  255,  274,  353,  386,  400,  448,  467,
            542,  565,  579,  626,  649,  732,  755,  769,  817,  840,  923,  946,  991,
            1087, 1110, 1168, 1239, 1307, 1359, 1380, 1464, 1507, 1529, 1539, 1555, 1571,
            1587, 1646, 1698, 1719, 1770, 1834, 1882, 1916, 1963, 2034, 2079, 2143, 2206,
            2270, 2283, 2299, 2315, 2347, 2415, 2428, 2444, 2460, 2493, 2595, 2676, 2814,
            2821, 2842, 2871, 2929, 2963, 3012, 3109, 3142, 3149,
        },
        15, // hookBytes
    },
    0xc6,  // previousCallEnd
    0x186, // nextCallEnd
    0x71,  // tableAddressOperand
    {0x7a,  0xea,  0x139, 0x1aa, 0x1fa, 0x25d, 0x2b0, 0x31b, 0x36f, 0x3cc, 0x40d, 0x470, 0x6da,
     0x4c0, 0x4f6, 0x57e, 0x658, 0x7ca, 0x7ca, 0x7ca, 0x709, 0x73c, 0x7ca, 0x76c, 0x79b}, // targets
};

inline constexpr CommandPattern commandsWithSharedCaseAt7ae{
    {
        commandIndex,
        "command",
        "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x48\x89\x7c\x24\x20\x44"
        "\x89\x44\x24\x18\x55\x41\x54\x41"sv,
        3115,
        {"6030db287889f25f471906835d78198a1fc97af8f7156b52f33fa88993c329de"},
        {
            44,   105,  113,  161,  194,  208,  255,  274,  353,  386,  400,  448,  467,  542,
            565,  579,  626,  649,  732,  755,  769,  817,  840,  903,  956,  1042, 1065, 1120,
            1191, 1261, 1313, 1334, 1416, 1459, 1481, 1498, 1514, 1530, 1597, 1649, 1670, 1724,
            1786, 1834, 1879, 1932, 2006, 2051, 2115, 2178, 2238, 2254, 2270, 2302, 2355, 2371,
            2387, 2419, 2515, 2596, 2734, 2741, 2762, 2791, 2849, 2883, 2932, 3029, 3062, 3069,
        },
        15, // hookBytes
    },
    0xc6,  // previousCallEnd
    0x186, // nextCallEnd
    0x71,  // tableAddressOperand
    {0x7a,  0xea,  0x139, 0x1aa, 0x1fa, 0x25d, 0x2b0, 0x31b, 0x36f, 0x3a9, 0x3ea, 0x443, 0x6a9,
     0x490, 0x4c9, 0x550, 0x61f, 0x7ae, 0x7ae, 0x7ae, 0x6de, 0x70c, 0x7ae, 0x73c, 0x779}, // targets
};

// Find the previous text position.
inline constexpr Rule previousRule = {
    previousIndex,
    "previous",
    "\x48\x83\xec\x18\x44\x8b\xc2\x0f\x10\x41\x08\x0f\x11\x04\x24\x85"
    "\xd2\x0f\x84\x8a\x00\x00\x00\x41\x8b\xd0\x45\x33\xc9\x48\x03\x14"sv,
    169,
    {"01872d70211f78ba8cfe5f4cc7611b5c27ac4e72c37607f2cf2c20d11d77db01"},
    {},
    15, // hookBytes
};

// Find the next text position.
inline constexpr Rule nextRule = {
    nextIndex,
    "next",
    "\x48\x83\xec\x18\x0f\x10\x41\x08\x8b\xca\x66\x48\x0f\x7e\xc0\x0f"
    "\x11\x04\x24\x44\x0f\xb6\x04\x01\x41\x80\xf8\x80\x73\x17\xb8\x01"sv,
    155,
    {"d7173216fcb37faf5a8dcea796e723d17eeb85309006727b1ac42282567435da"},
    {},
    15, // hookBytes
};

// Send a native editor event.
inline constexpr Rule emitRule = {
    emitIndex,
    "emit",
    "\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18\x48"
    "\x89\x7c\x24\x20\x41\x54\x41\x56\x41\x57\x48\x83\xec\x20\x48\x8b"sv,
    426,
    {"0918f192ec3ad6c1cbd6384cb7f8bc212728895db332eb1123087ac63dfce192"},
    {33, 114, 216, 311, 326},
    15, // hookBytes
};

// Create a UI node.
inline constexpr UiReferencePattern createPattern{
    {
        createIndex,
        "create",
        "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x48\x89\x7c\x24\x18\x4c"
        "\x89\x74\x24\x20\x55\x48\x8d\x6c\x24\xa9\x48\x81\xec\xf0\x00\x00"sv,
        3401,
        {"eaf7f1a214d4c416a0236b0bb1595739ee39f9b12c71a0db53d8a8c87c5d730e"},
        {
            40,   50,   108,  122,  136,  178,  211,  257,  289,  331,  360,  398,  428,  470,
            502,  544,  576,  618,  648,  694,  724,  770,  827,  881,  938,  992,  1022, 1064,
            1094, 1136, 1166, 1212, 1242, 1284, 1314, 1356, 1386, 1424, 1456, 1498, 1531, 1577,
            1610, 1652, 1685, 1731, 1764, 1810, 1840, 1878, 1911, 1957, 1987, 2029, 2061, 2099,
            2131, 2173, 2203, 2245, 2275, 2321, 2351, 2393, 2423, 2465, 2497, 2543, 2575, 2617,
            2649, 2691, 2721, 2742, 2788, 2818, 2860, 2977, 3179, 3197,
        },
        15, // hookBytes
    },
    0x36, // uiReferenceEnd
};

// Read a native UI property.
inline constexpr UiReferencePattern propertyPattern{
    {propertyIndex,
     "property",
     "\x40\x53\x48\x83\xec\x20\x33\xd2\x48\x8b\xd9\x48\x85\xc9\x0f\x84"
     "\x94\x00\x00\x00"sv,
     178,
     {"0d424b24936a97311f052fbe42eddf8eb7510037936397836b633f48ad726151"},
     {23, 136, 174}},
    0x1b, // uiReferenceEnd
};

// Paint the UI, including selection rectangles.
inline constexpr PaintPattern paintPattern{
    {paintIndex,
     "paint",
     "\x44\x0f\x29\x94\x24\xa0\x06\x00\x00\x45\x85\xc0\x0f\x84\xbe\x01"
     "\x00\x00\xf3\x0f\x10\x45\x10\x8b\xc3\xf3\x41\x0f\x5c\xc6\x41\x0f"sv,
     10164,
     {"1d8752fb3320f9f5b9ee1abf72e41806c23fd3d54feaac2fd9e5ce8e9d4de624"},
     {
         148,  354,  410,  467,  581,  620,  654,  725,  781,  795,  823,   851,   946,  974,
         1019, 1918, 1936, 2057, 2081, 6047, 6073, 6100, 6169, 6256, 6265,  7261,  7286, 7478,
         7504, 7550, 7557, 7769, 8711, 8736, 8920, 8946, 9887, 9912, 10073, 10125,
     }},
    0x1874, // drawTextCallEnd
    0x1e5d, // drawQuadCallEnd
};

struct EditorProfile {
    const Rule& previous;
    const Rule& next;
    const BuildEditorPattern& build;
    const ClickPattern& click;
    const DragPattern& drag;
    const CommandPattern& command;
    const Rule& emit;
    const UiReferencePattern& create;
    const UiReferencePattern& property;
    const PaintPattern& paint;

    constexpr std::array<const Rule*, functionCount> rules() const {
        return {&previous,     &next, &build.rule,  &click.rule,    &drag.rule,
                &command.rule, &emit, &create.rule, &property.rule, &paint.rule};
    }
};

inline constexpr EditorProfile editorWithClickStackAllocation{
    previousRule,
    nextRule,
    buildEditorC1c5422f,
    clickWithStackAllocation,
    dragSavingR15,
    commandsWithSharedCaseAt7ca,
    emitRule,
    createPattern,
    propertyPattern,
    paintPattern,
};

inline constexpr EditorProfile editorWithClickR12AndR13Saves{
    previousRule,
    nextRule,
    buildEditorC22e7cd4,
    clickSavingR12AndR13,
    dragSavingR12,
    commandsWithSharedCaseAt7ae,
    emitRule,
    createPattern,
    propertyPattern,
    paintPattern,
};

} // namespace editorDiscovery
