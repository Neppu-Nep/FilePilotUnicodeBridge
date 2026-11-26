#pragma once

#include "compatibility.h"
#include "native.h"
#include <atomic>
#include <string>

namespace fp {

struct Settings {
    std::wstring directory;
    std::wstring fontFamily = L"Segoe UI";
    bool useDirectWrite = true;
    size_t bitmapCacheBytes = 4 * 1024 * 1024;
    size_t textLayoutLimit = 512;
    bool logStartup = false;
};

// File Pilot keeps the hooks for the lifetime of the process.
struct Runtime {
    uintptr_t imageBase = 0;
    discovery::Result rendererSymbols;
    editorDiscovery::Result editorSymbols;
    std::atomic<bool> d3dDeviceCreated{false};
    std::atomic<uint64_t> presentedFrames{0};
};

extern Settings settings;
extern Runtime runtime;

void loadSettings(HINSTANCE module);
std::wstring fromUtf8(const char* text, int length);
bool unicodeRenderingEnabled();
bool needsWindowsText(const Text* text);

} // namespace fp
