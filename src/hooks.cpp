#include "hooks.h"
#include "runtime.h"

#include <array>
#include <cstring>
#include <vector>

namespace fp {
namespace {

constexpr size_t executableBlockBytes = 4096;
constexpr size_t jumpBytes = 14;
constexpr size_t jumpTargetOffset = 6;
constexpr size_t functionTableOffset = 0x300;
constexpr size_t unwindInfoOffset = 0x320;
constexpr unsigned volatileVectorRegisters = 6;
constexpr unsigned vectorRegisterBytes = 16;
constexpr unsigned vectorSaveOffset = 0x40;
constexpr unsigned bridgePrologueBytes = 17;
constexpr unsigned bridgeStackBytes = 6 * sizeof(uintptr_t) + 0xa8;

std::vector<unsigned char*> registerBridges;

std::array<unsigned char, jumpBytes> absoluteJump(uintptr_t destination) {
    // jmp qword ptr [rip+0], followed by its 64-bit destination.
    std::array<unsigned char, jumpBytes> jump{0xff, 0x25, 0, 0, 0, 0};
    memcpy(jump.data() + jumpTargetOffset, &destination, sizeof(destination));
    return jump;
}

std::vector<unsigned char> bridgeCode(void* callback) {
    // clang-format off
    std::vector<unsigned char> code = {
        0x51, 0x52,                         // push rcx; push rdx
        0x41, 0x50, 0x41, 0x51,             // push r8; push r9
        0x41, 0x52, 0x41, 0x53,             // push r10; push r11
        0x48, 0x81, 0xec, 0xa8, 0, 0, 0    // sub rsp, 0xa8
    };
    // clang-format on
    auto append = [&](std::initializer_list<unsigned char> instruction) {
        code.insert(code.end(), instruction);
    };
    auto vectorAccess = [&](unsigned char opcode, unsigned index) {
        // movdqu [rsp+offset], xmmN (0x7f), or xmmN, [rsp+offset] (0x6f).
        append(
            {0xf3, 0x0f, opcode, static_cast<unsigned char>(0x84 + (index << 3)), 0x24,
             static_cast<unsigned char>(vectorSaveOffset + index * vectorRegisterBytes), 0, 0, 0});
    };
    for (unsigned index = 0; index < volatileVectorRegisters; ++index) {
        vectorAccess(0x7f, index);
    }

    // Caller stack positions include the six pushes and the 0xa8-byte frame.
    // The callback receives the original fifth argument and return address.
    // clang-format off
    append({0x48, 0x8b, 0x84, 0x24, 0x00, 0x01, 0, 0}); // mov rax, [rsp+0x100]
    append({0x48, 0x89, 0x44, 0x24, 0x20});              // mov [rsp+0x20], rax
    append({0x48, 0x8b, 0x84, 0x24, 0xd8, 0, 0, 0});   // mov rax, [rsp+0xd8]
    append({0x48, 0x89, 0x44, 0x24, 0x28});              // mov [rsp+0x28], rax
    append({0x48, 0xb8});                               // mov rax, callback
    // clang-format on
    uintptr_t address = reinterpret_cast<uintptr_t>(callback);
    for (unsigned index = 0; index < sizeof(address); ++index) {
        code.push_back(static_cast<unsigned char>(address >> (8 * index)));
    }
    append({0xff, 0xd0}); // call rax

    for (unsigned index = 0; index < volatileVectorRegisters; ++index) {
        vectorAccess(0x6f, index);
    }
    // clang-format off
    append({0x48, 0x81, 0xc4, 0xa8, 0, 0, 0,            // add rsp, 0xa8
            0x41, 0x5b, 0x41, 0x5a,                    // pop r11; pop r10
            0x41, 0x59, 0x41, 0x58,                    // pop r9; pop r8
            0x5a, 0x59, 0xc3});                        // pop rdx; pop rcx; ret
    // clang-format on
    return code;
}

} // namespace

// The trampoline runs the instructions displaced by the hook, then jumps back.
void* prepareHook(std::vector<InlineHook>& hooks, const FunctionMatch& function, void* target) {
    auto& hook = hooks.emplace_back();
    const auto prologueBytes = function.hookBytes;
    hook.source = reinterpret_cast<unsigned char*>(runtime.imageBase + function.rva);
    hook.target = target;
    hook.size = prologueBytes;
    if (prologueBytes < jumpBytes || prologueBytes > sizeof(hook.original)) {
        return nullptr;
    }
    hook.trampoline = static_cast<unsigned char*>(
        VirtualAlloc(nullptr, executableBlockBytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!hook.trampoline) {
        return nullptr;
    }
    memcpy(hook.original, hook.source, prologueBytes);
    memcpy(hook.trampoline, hook.source, prologueBytes);
    auto resumeOriginal = absoluteJump(reinterpret_cast<uintptr_t>(hook.source) + prologueBytes);
    memcpy(hook.trampoline + prologueBytes, resumeOriginal.data(), resumeOriginal.size());

    DWORD oldProtection;
    if (!VirtualProtect(hook.trampoline, executableBlockBytes, PAGE_EXECUTE_READ, &oldProtection)) {
        return nullptr;
    }
    FlushInstructionCache(
        GetCurrentProcess(), hook.trampoline, prologueBytes + resumeOriginal.size());
    return hook.trampoline;
}

bool installHook(InlineHook& hook) {
    DWORD oldProtection;
    if (!VirtualProtect(hook.source, hook.size, PAGE_EXECUTE_READWRITE, &oldProtection)) {
        return false;
    }
    auto jump = absoluteJump(reinterpret_cast<uintptr_t>(hook.target));
    memcpy(hook.source, jump.data(), jump.size());
    memset(hook.source + jump.size(), 0x90, hook.size - jump.size()); // Pad with x64 NOPs.
    hook.installed = true;
    FlushInstructionCache(GetCurrentProcess(), hook.source, hook.size);
    DWORD ignored;
    return VirtualProtect(hook.source, hook.size, oldProtection, &ignored) != FALSE;
}

bool rollbackHooks(std::vector<InlineHook>& hooks) {
    bool allDetached = true;
    for (auto& hook : hooks) {
        bool detached = !hook.installed;
        if (hook.installed) {
            DWORD oldProtection;
            if (VirtualProtect(hook.source, hook.size, PAGE_EXECUTE_READWRITE, &oldProtection)) {
                memcpy(hook.source, hook.original, hook.size);
                FlushInstructionCache(GetCurrentProcess(), hook.source, hook.size);
                VirtualProtect(hook.source, hook.size, oldProtection, &oldProtection);
                detached = true;
                hook.installed = false;
            }
        }
        if (detached && hook.trampoline) {
            VirtualFree(hook.trampoline, 0, MEM_RELEASE);
        }
        allDetached &= detached;
    }
    return allDetached;
}

void* replacePointer(void** slot, void* replacement) {
    DWORD oldProtection;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProtection)) {
        return nullptr;
    }
    void* previous = *slot;
    *slot = replacement;
    VirtualProtect(slot, sizeof(void*), oldProtection, &oldProtection);
    return previous;
}

void* createRegisterBridge(void* callback) {
    auto code = bridgeCode(callback);
    auto block = static_cast<unsigned char*>(
        VirtualAlloc(nullptr, executableBlockBytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!block) {
        return nullptr;
    }
    memcpy(block, code.data(), code.size());
    RUNTIME_FUNCTION function{0, static_cast<DWORD>(code.size()), unwindInfoOffset};
    memcpy(block + functionTableOffset, &function, sizeof(function));

    // UNWIND_INFO v1, two slots: UWOP_ALLOC_LARGE for the complete stack frame.
    const unsigned char unwind[] = {1, bridgePrologueBytes,  2, 0, bridgePrologueBytes,
                                    1, bridgeStackBytes / 8, 0};
    memcpy(block + unwindInfoOffset, unwind, sizeof(unwind));
    DWORD oldProtection;
    if (!VirtualProtect(block, executableBlockBytes, PAGE_EXECUTE_READ, &oldProtection)) {
        VirtualFree(block, 0, MEM_RELEASE);
        return nullptr;
    }
    FlushInstructionCache(GetCurrentProcess(), block, code.size());
    auto table = reinterpret_cast<PRUNTIME_FUNCTION>(block + functionTableOffset);
    if (!RtlAddFunctionTable(table, 1, reinterpret_cast<DWORD64>(block))) {
        VirtualFree(block, 0, MEM_RELEASE);
        return nullptr;
    }
    try {
        registerBridges.push_back(block);
    } catch (...) {
        RtlDeleteFunctionTable(table);
        VirtualFree(block, 0, MEM_RELEASE);
        throw;
    }
    return block;
}

void releaseRegisterBridges() {
    for (auto block : registerBridges) {
        RtlDeleteFunctionTable(reinterpret_cast<PRUNTIME_FUNCTION>(block + functionTableOffset));
        VirtualFree(block, 0, MEM_RELEASE);
    }
    registerBridges.clear();
}

// The lookup table stores import names. The address table holds the pointers File Pilot calls.
void visitImports(ImportVisitor visitor) {
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(runtime.imageBase);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(runtime.imageBase + dos->e_lfanew);
    auto descriptors = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(
        runtime.imageBase +
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (auto descriptor = descriptors; descriptor->Name; ++descriptor) {
        auto lookup = reinterpret_cast<IMAGE_THUNK_DATA64*>(
            runtime.imageBase + descriptor->OriginalFirstThunk);
        auto iat =
            reinterpret_cast<IMAGE_THUNK_DATA64*>(runtime.imageBase + descriptor->FirstThunk);
        for (; lookup->u1.AddressOfData; ++lookup, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL64(lookup->u1.Ordinal)) {
                continue;
            }
            auto symbol = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(
                runtime.imageBase + lookup->u1.AddressOfData);
            visitor(
                reinterpret_cast<const char*>(symbol->Name),
                reinterpret_cast<void**>(&iat->u1.Function));
        }
    }
}

} // namespace fp
