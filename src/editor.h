#pragma once

#include "hooks.h"
#include "native.h"

namespace fp {

bool prepareEditorHooks(std::vector<InlineHook>& hooks);
void measureEditorCaret(void* font, const Text* prefix, uint64_t& size, uintptr_t caller);

// Caller holds textMutex. Paint uses a snapshot of the editor state.
void paintEditorSelection(
    void* font, const Rect* rect, const Text* text, const Color* color, const TextStyle* style);

} // namespace fp
