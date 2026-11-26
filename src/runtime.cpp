#include "runtime.h"
#include "binary_layout.h"
#include <algorithm>

namespace fp {

Settings settings;
Runtime runtime;

std::wstring fromUtf8(const char* text, int byteCount) {
    int characterCount =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, byteCount, nullptr, 0);
    std::wstring utf16(characterCount, 0);
    if (characterCount)
        MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, text, byteCount, utf16.data(), characterCount);
    return utf16;
}

bool needsWindowsText(const Text* text) {
    if (!text || !text->data || text->size > layout::maxUtf8Bytes)
        return false;
    if (std::all_of(text->data, text->data + text->size, [](unsigned char byte) {
            return byte < 128;
        }))
        return false;
    auto utf16 = fromUtf8(text->data, (int)text->size);
    if (utf16.empty())
        return false;
    // File Pilot uses private-use characters for icons in its own font.
    for (wchar_t character : utf16)
        if (character >= layout::privateUseBegin && character <= layout::privateUseEnd)
            return false;
    return true;
}

bool unicodeRenderingEnabled() {
    return settings.useDirectWrite && runtime.d3dDeviceCreated;
}

void loadSettings(HINSTANCE instance) {
    runtime.imageBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    wchar_t path[32768];
    GetModuleFileNameW(instance, path, 32768);
    settings.directory = path;
    settings.directory.resize(settings.directory.find_last_of(L"\\/"));
    auto ini = settings.directory + L"\\unicode.ini";
    wchar_t value[32768]{};
    constexpr wchar_t currentSection[] = L"UnicodeBridge";
    // Older INI files put the same settings under Prototype.
    const wchar_t* settingsSection =
        GetPrivateProfileSectionW(currentSection, value, 32768, ini.c_str()) ? currentSection
                                                                           : L"Prototype";
    // "prototype" is the existing setting value for the DirectWrite path.
    constexpr wchar_t directWriteMode[] = L"prototype";
    GetPrivateProfileStringW(settingsSection, L"Mode", directWriteMode, value, 32768, ini.c_str());
    settings.useDirectWrite = wcscmp(value, directWriteMode) == 0;
    value[0] = 0;
    if (GetEnvironmentVariableW(L"FPUR_MODE", value, 32768))
        settings.useDirectWrite = wcscmp(value, directWriteMode) == 0;
    GetPrivateProfileStringW(
        settingsSection, L"FontFamily", L"Segoe UI", value, 32768, ini.c_str());
    settings.fontFamily = value;
    settings.bitmapCacheBytes =
        (size_t)std::clamp(
            GetPrivateProfileIntW(settingsSection, L"CacheKiB", 4096, ini.c_str()), 64u, 65536u) *
        1024;
    settings.textLayoutLimit = std::clamp(
        GetPrivateProfileIntW(settingsSection, L"LayoutLimit", 512, ini.c_str()), 32u, 16384u);
    // Keep honoring the old INI key when LogStartup is absent.
    const bool legacyLogStartup =
        GetPrivateProfileIntW(settingsSection, L"Diagnostics", 0, ini.c_str()) != 0;
    settings.logStartup =
        GetPrivateProfileIntW(settingsSection, L"LogStartup", legacyLogStartup, ini.c_str()) != 0;
    if (GetEnvironmentVariableW(L"FPUR_DIAGNOSTICS", value, 32768))
        settings.logStartup = wcscmp(value, L"0") != 0;
}

} // namespace fp
