#include "editor.h"
#include "graphics.h"
#include "hooks.h"
#include "renderer.h"
#include "runtime.h"
#include <dwmapi.h>
#include <psapi.h>

// File Pilot imports this entry point from dwmapi.dll. Forward it to Windows.
extern "C" __declspec(dllexport) HRESULT WINAPI
DwmSetWindowAttribute(HWND window, DWORD attr, LPCVOID value, DWORD size) {
    using SystemDwmFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static SystemDwmFn systemDwmSetWindowAttribute = nullptr;
    if (!systemDwmSetWindowAttribute) {
        wchar_t path[MAX_PATH];
        GetSystemDirectoryW(path, MAX_PATH);
        wcscat_s(path, L"\\dwmapi.dll");
        systemDwmSetWindowAttribute = reinterpret_cast<SystemDwmFn>(
            GetProcAddress(LoadLibraryW(path), "DwmSetWindowAttribute"));
    }
    return systemDwmSetWindowAttribute ? systemDwmSetWindowAttribute(window, attr, value, size)
                                       : E_FAIL;
}

namespace fp {

static void logStartupStatus(const std::string& status) {
    if (!settings.logStartup)
        return;

    const auto path = settings.directory + L"\\unicode-bridge.log";
    HANDLE file = CreateFileW(
        path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    const auto line = "FilePilot Unicode Bridge v0.1: " + status + "\r\n";
    DWORD written;
    WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(file);
}

static bool findFilePilotFunctions() {
    MODULEINFO info{};
    try {
        if (!GetModuleInformation(
                GetCurrentProcess(), (HMODULE)runtime.imageBase, &info, sizeof(info))) {
            logStartupStatus("Unable to inspect the File Pilot executable");
            return false;
        }
        if (!discovery::resolve(
                (void*)runtime.imageBase, info.SizeOfImage, runtime.rendererSymbols,
                runtime.editorSymbols)) {
            if (!runtime.editorSymbols.failure.empty())
                logStartupStatus("Unsupported FilePilot editor: " + runtime.editorSymbols.failure);
            else
                logStartupStatus(
                    "Unsupported FilePilot renderer: " + runtime.rendererSymbols.failure);
            return false;
        }
    } catch (...) {
        logStartupStatus("Unable to check compatibility");
        return false;
    }
    return true;
}

static bool installTextHooks() {
    std::vector<InlineHook> hooks;

    // Prepare every path back to the original code before redirecting any calls.
    bool prepared = false;
    try {
        prepared = prepareRendererHooks(hooks) && prepareEditorHooks(hooks);
    } catch (...) {
        // The list already contains the hooks prepared before the allocation failed.
    }
    if (!prepared) {
        if (rollbackHooks(hooks))
            releaseRegisterBridges();
        logStartupStatus("Unable to prepare text hooks");
        return false;
    }

    for (auto& hook : hooks) {
        if (!installHook(hook)) {
            if (rollbackHooks(hooks))
                releaseRegisterBridges();
            logStartupStatus("Unable to install text hooks");
            return false;
        }
    }
    return true;
}

} // namespace fp

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    using namespace fp;
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(instance);
    loadSettings(instance);

    if (!findFilePilotFunctions())
        return TRUE;
    if (!installTextHooks())
        return TRUE;
    installGraphicsImports();
    logStartupStatus(
        settings.useDirectWrite ? "Text hooks installed"
                                : "Loaded with Unicode rendering disabled by Mode");
    return TRUE;
}
