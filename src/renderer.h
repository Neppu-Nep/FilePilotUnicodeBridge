#pragma once

#include "hooks.h"
#include "native.h"
#include <dwrite.h>
#include <mutex>
#include <string>

namespace fp {

struct BitmapSlot;

// Hold textMutex while using a cached entry. AddRef the DirectWrite layout
// if you need it after releasing the lock.
struct TextLayout {
    IDWriteTextLayout* layout = nullptr;
    DWRITE_TEXT_METRICS metrics{};
    std::wstring text;
    float baseline = 0;
    uint64_t lastUse = 0;
    BitmapSlot* bitmap = nullptr;
    ~TextLayout();
};

extern std::mutex textMutex;
TextLayout* findTextLayout(void* font, const Text* text, int width = 0, int truncate = 0);
bool prepareRendererHooks(std::vector<InlineHook>& hooks);

} // namespace fp
