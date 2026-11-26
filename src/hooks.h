#pragma once

#include "native.h"
#include <vector>

namespace fp {

struct FunctionMatch;

struct InlineHook {
    unsigned char* source = nullptr;
    void* target = nullptr;
    size_t size = 0;
    unsigned char original[32]{};
    unsigned char* trampoline = nullptr;
    bool installed = false;
};

// Record the hook for rollback and return the callable copy of its original entry point.
void* prepareHook(std::vector<InlineHook>& hooks, const FunctionMatch& function, void* target);
bool installHook(InlineHook& hook);
bool rollbackHooks(std::vector<InlineHook>& hooks);
void* replacePointer(void** slot, void* replacement);

// Save the volatile registers File Pilot expects to keep. The callback receives
// the native fifth argument and return address as its last two arguments.
void* createRegisterBridge(void* callback);
void releaseRegisterBridges();

using ImportVisitor = void (*)(const char* name, void** address);
void visitImports(ImportVisitor visitor);

} // namespace fp
