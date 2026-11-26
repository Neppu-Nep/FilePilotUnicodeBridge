#pragma once

#include "../compatibility.h"
#include <initializer_list>
#include <string_view>

namespace discovery {

struct Rule {
    size_t functionIndex;
    const char* name;
    // The sv suffix preserves zero bytes inside a binary signature.
    std::string_view signature;
    size_t bytesToHash;
    std::initializer_list<std::string_view> acceptedHashes;
    // Each offset marks a four-byte address field to zero in the copy we hash.
    std::initializer_list<uint16_t> addressOffsets;
    // Whole instructions that can run from the trampoline. Zero means no hook.
    size_t hookBytes = 0;
};

} // namespace discovery
