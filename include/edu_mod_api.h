#pragma once

// EducationDLL ModMenu API (v2 - fully backward-compatible with v1)
//
// ModMenu-inspired plugin configuration API for EducationDLL (UWP Minecraft Education).
// A mod DLL can export metadata and either:
//   1. Declarative settings via EduMod_RegisterConfig + EduMod_SaveConfig (+ optional EduMod_OnAction / EduMod_ResetConfig)
//      -> option.exe automatically renders a rich native UI for the settings.
//      v1 controls: Category, Bool, Int, Float, String, Choice, FilePath, Button
//      v2 controls: IntSlider, FloatSlider, Color (RGB/ARGB picker), Keybind (VK recorder),
//                   Multiline text, InfoText (info/tip/warning banner), Separator
//   2. A custom native window via EduMod_OpenConfigWindow(HWND parentHwnd, const wchar_t* modsDir)
//      -> option.exe lets the mod open its own Win32/custom settings dialog.
//   3. Both (declarative settings + a button to open the custom dialog).
//
// IMPORTANT FOR DLL AUTHORS:
//   option.exe loads API-enabled DLLs into its own process to query metadata and settings.
//   In DllMain(DLL_PROCESS_ATTACH), call EduMod_IsOptionHost() and skip game hooking /
//   background threads when it returns non-zero!

#include <windows.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#endif

#define EDUMOD_API_VERSION 2u
#define EDUMOD_OPTION_HOST_ENV L"EDUDLL_OPTION_HOST"

#define EDUMOD_FLAG_NONE          0u
#define EDUMOD_FLAG_HAS_CONFIG    (1u << 0)
#define EDUMOD_FLAG_CUSTOM_DIALOG (1u << 1)

// InfoText banner styles (for addInfoText)
#define EDUMOD_INFO_NOTE    0
#define EDUMOD_INFO_TIP     1
#define EDUMOD_INFO_WARNING 2

#ifndef EDUMOD_EXPORT
#ifdef __cplusplus
#define EDUMOD_EXPORT extern "C" __declspec(dllexport)
#else
#define EDUMOD_EXPORT __declspec(dllexport)
#endif
#endif

// Exported symbol names (for host lookup via GetProcAddress)
#define EDUMOD_SYM_GET_INFO           "EduMod_GetInfo"
#define EDUMOD_SYM_REGISTER_CONFIG    "EduMod_RegisterConfig"
#define EDUMOD_SYM_SAVE_CONFIG        "EduMod_SaveConfig"
#define EDUMOD_SYM_ON_ACTION          "EduMod_OnAction"
#define EDUMOD_SYM_RESET_CONFIG       "EduMod_ResetConfig"
#define EDUMOD_SYM_OPEN_CONFIG_WINDOW "EduMod_OpenConfigWindow"

// Returns 1 if the DLL is currently loaded by EducationDLL's option.exe, 0 otherwise.
static inline int EduMod_IsOptionHost(void) {
    wchar_t buf[8];
    DWORD len = GetEnvironmentVariableW(EDUMOD_OPTION_HOST_ENV, buf, 8);
    return (len == 1 && buf[0] == L'1') ? 1 : 0;
}

#ifdef __cplusplus
extern "C" {
#endif

// Keep EduModInfo ABI-identical to v1 so existing DLLs keep working unchanged.
typedef struct EduModInfo {
    uint32_t structSize;
    uint32_t apiVersion;
    wchar_t id[64];
    wchar_t name[128];
    wchar_t version[32];
    wchar_t author[128];
    wchar_t description[512];
    wchar_t homepage[256];
    wchar_t iconPath[512]; // Absolute path or path relative to the DLL's folder (.ico/.png/.jpg/.bmp)
    uint32_t flags;        // Bitmask of EDUMOD_FLAG_*
} EduModInfo;

typedef struct EduModConfigHost {
    uint32_t structSize;
    uint32_t apiVersion;

    // --- v1 callbacks ---
    void (WINAPI* addCategory)(void* ctx, const wchar_t* title);
    void (WINAPI* addBool)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, int currentValue);
    void (WINAPI* addInt)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, int currentValue, int minValue, int maxValue, int step);
    void (WINAPI* addFloat)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, double currentValue, double minValue, double maxValue, double step);
    void (WINAPI* addString)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, const wchar_t* currentValue, int maxLen);
    void (WINAPI* addChoice)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, int currentIndex, const wchar_t* const* options, int optionCount);
    void (WINAPI* addFilePath)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, const wchar_t* currentValue, const wchar_t* filter, int isFolder);
    void (WINAPI* addButton)(void* ctx, const wchar_t* actionKey, const wchar_t* label, const wchar_t* description, const wchar_t* buttonText);

    // --- v2 callbacks (appended for ABI backward compatibility) ---
    void (WINAPI* addIntSlider)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, int currentValue, int minValue, int maxValue, int step);
    void (WINAPI* addFloatSlider)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, double currentValue, double minValue, double maxValue, double step);
    // Color value format: 0x00RRGGBB (when includeAlpha == 0) or 0xAARRGGBB (when includeAlpha != 0)
    void (WINAPI* addColor)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, uint32_t currentColor, int includeAlpha);
    // Keybind value: Windows Virtual-Key code (VK_*), 0 = unbound
    void (WINAPI* addKeybind)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, int currentVkCode);
    // Multi-line text box (heightLines defaults to 3-4 if <= 0)
    void (WINAPI* addMultiline)(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* description, const wchar_t* currentValue, int maxLen, int heightLines);
    // Read-only info/tip/warning banner (style = EDUMOD_INFO_*)
    void (WINAPI* addInfoText)(void* ctx, const wchar_t* title, const wchar_t* text, int style);
    // Visual horizontal separator
    void (WINAPI* addSeparator)(void* ctx);
} EduModConfigHost;

typedef struct EduModConfigValues {
    uint32_t structSize;
    uint32_t apiVersion;
    void* ctx;

    // --- v1 getters ---
    int (WINAPI* getBool)(void* ctx, const wchar_t* key, int defaultValue);
    int (WINAPI* getInt)(void* ctx, const wchar_t* key, int defaultValue);
    double (WINAPI* getFloat)(void* ctx, const wchar_t* key, double defaultValue);
    // Copies string into outBuf (null-terminated) and returns length copied (excluding null), or -1 if key not found.
    int (WINAPI* getString)(void* ctx, const wchar_t* key, wchar_t* outBuf, int outBufCap);
    int (WINAPI* getChoice)(void* ctx, const wchar_t* key, int defaultValue);

    // --- v2 getters (appended for ABI backward compatibility) ---
    uint32_t (WINAPI* getColor)(void* ctx, const wchar_t* key, uint32_t defaultColor);
    int (WINAPI* getKeybind)(void* ctx, const wchar_t* key, int defaultVkCode);
} EduModConfigValues;

// Function pointer typedefs for host (option.exe)
typedef int (WINAPI* EduMod_GetInfoFn)(EduModInfo* outInfo);
typedef int (WINAPI* EduMod_RegisterConfigFn)(const EduModConfigHost* host, void* hostCtx);
typedef int (WINAPI* EduMod_SaveConfigFn)(const EduModConfigValues* values, wchar_t* outErrorMsg, int outErrorMsgCap);
typedef int (WINAPI* EduMod_OnActionFn)(const wchar_t* actionKey, HWND parentHwnd, wchar_t* outMessage, int outMessageCap);
typedef int (WINAPI* EduMod_ResetConfigFn)(wchar_t* outErrorMsg, int outErrorMsgCap);
typedef int (WINAPI* EduMod_OpenConfigWindowFn)(HWND parentHwnd, const wchar_t* modsDir);

#ifdef __cplusplus
} // extern "C"

namespace edumod {

template <size_t N>
inline void CopyWide(wchar_t (&dst)[N], const wchar_t* src) {
    if (!src) {
        dst[0] = L'\0';
        return;
    }
    wcsncpy_s(dst, N, src, _TRUNCATE);
}

inline void CopyWideBuf(wchar_t* dst, int dstCap, const wchar_t* src) {
    if (!dst || dstCap <= 0) return;
    if (!src) {
        dst[0] = L'\0';
        return;
    }
    wcsncpy_s(dst, static_cast<size_t>(dstCap), src, _TRUNCATE);
}

class ConfigBuilder {
public:
    ConfigBuilder(const EduModConfigHost* host, void* ctx)
        : host_(host), ctx_(ctx) {}

    void Category(const wchar_t* title) const {
        if (host_ && host_->addCategory) host_->addCategory(ctx_, title);
    }

    void Bool(const wchar_t* key, const wchar_t* label, const wchar_t* description, bool value) const {
        if (host_ && host_->addBool) host_->addBool(ctx_, key, label, description, value ? 1 : 0);
    }

    void Int(const wchar_t* key, const wchar_t* label, const wchar_t* description, int value, int minVal, int maxVal, int step = 1) const {
        if (host_ && host_->addInt) host_->addInt(ctx_, key, label, description, value, minVal, maxVal, step);
    }

    void IntSlider(const wchar_t* key, const wchar_t* label, const wchar_t* description, int value, int minVal, int maxVal, int step = 1) const {
        if (HasV2Field(offsetof(EduModConfigHost, addIntSlider)) && host_->addIntSlider) {
            host_->addIntSlider(ctx_, key, label, description, value, minVal, maxVal, step);
        } else {
            Int(key, label, description, value, minVal, maxVal, step);
        }
    }

    void Float(const wchar_t* key, const wchar_t* label, const wchar_t* description, double value, double minVal, double maxVal, double step = 0.1) const {
        if (host_ && host_->addFloat) host_->addFloat(ctx_, key, label, description, value, minVal, maxVal, step);
    }

    void FloatSlider(const wchar_t* key, const wchar_t* label, const wchar_t* description, double value, double minVal, double maxVal, double step = 0.1) const {
        if (HasV2Field(offsetof(EduModConfigHost, addFloatSlider)) && host_->addFloatSlider) {
            host_->addFloatSlider(ctx_, key, label, description, value, minVal, maxVal, step);
        } else {
            Float(key, label, description, value, minVal, maxVal, step);
        }
    }

    void String(const wchar_t* key, const wchar_t* label, const wchar_t* description, const std::wstring& value, int maxLen = 512) const {
        if (host_ && host_->addString) host_->addString(ctx_, key, label, description, value.c_str(), maxLen);
    }

    void Multiline(const wchar_t* key, const wchar_t* label, const wchar_t* description, const std::wstring& value, int maxLen = 2048, int heightLines = 4) const {
        if (HasV2Field(offsetof(EduModConfigHost, addMultiline)) && host_->addMultiline) {
            host_->addMultiline(ctx_, key, label, description, value.c_str(), maxLen, heightLines);
        } else {
            String(key, label, description, value, maxLen);
        }
    }

    void Choice(const wchar_t* key, const wchar_t* label, const wchar_t* description, int currentIndex, const std::vector<const wchar_t*>& options) const {
        if (host_ && host_->addChoice) {
            host_->addChoice(ctx_, key, label, description, currentIndex, options.data(), static_cast<int>(options.size()));
        }
    }

    void FilePath(const wchar_t* key, const wchar_t* label, const wchar_t* description, const std::wstring& value, const wchar_t* filter = nullptr, bool isFolder = false) const {
        if (host_ && host_->addFilePath) {
            host_->addFilePath(ctx_, key, label, description, value.c_str(), filter, isFolder ? 1 : 0);
        }
    }

    void Button(const wchar_t* actionKey, const wchar_t* label, const wchar_t* description, const wchar_t* buttonText) const {
        if (host_ && host_->addButton) {
            host_->addButton(ctx_, actionKey, label, description, buttonText);
        }
    }

    void Color(const wchar_t* key, const wchar_t* label, const wchar_t* description, uint32_t colorRgbOrArgb, bool includeAlpha = false) const {
        if (HasV2Field(offsetof(EduModConfigHost, addColor)) && host_->addColor) {
            host_->addColor(ctx_, key, label, description, colorRgbOrArgb, includeAlpha ? 1 : 0);
        }
    }

    void Keybind(const wchar_t* key, const wchar_t* label, const wchar_t* description, int vkCode) const {
        if (HasV2Field(offsetof(EduModConfigHost, addKeybind)) && host_->addKeybind) {
            host_->addKeybind(ctx_, key, label, description, vkCode);
        }
    }

    void InfoText(const wchar_t* title, const wchar_t* text, int style = EDUMOD_INFO_NOTE) const {
        if (HasV2Field(offsetof(EduModConfigHost, addInfoText)) && host_->addInfoText) {
            host_->addInfoText(ctx_, title, text, style);
        }
    }

    void Separator() const {
        if (HasV2Field(offsetof(EduModConfigHost, addSeparator)) && host_->addSeparator) {
            host_->addSeparator(ctx_);
        }
    }

private:
    bool HasV2Field(size_t offset) const {
        return host_ && host_->structSize >= offset + sizeof(void*);
    }

    const EduModConfigHost* host_;
    void* ctx_;
};

class ConfigReader {
public:
    explicit ConfigReader(const EduModConfigValues* values) : values_(values) {}

    bool Bool(const wchar_t* key, bool defaultValue = false) const {
        if (!values_ || !values_->getBool) return defaultValue;
        return values_->getBool(values_->ctx, key, defaultValue ? 1 : 0) != 0;
    }

    int Int(const wchar_t* key, int defaultValue = 0) const {
        if (!values_ || !values_->getInt) return defaultValue;
        return values_->getInt(values_->ctx, key, defaultValue);
    }

    double Float(const wchar_t* key, double defaultValue = 0.0) const {
        if (!values_ || !values_->getFloat) return defaultValue;
        return values_->getFloat(values_->ctx, key, defaultValue);
    }

    int Choice(const wchar_t* key, int defaultValue = 0) const {
        if (!values_ || !values_->getChoice) return defaultValue;
        return values_->getChoice(values_->ctx, key, defaultValue);
    }

    std::wstring String(const wchar_t* key, const std::wstring& defaultValue = L"") const {
        if (!values_ || !values_->getString) return defaultValue;
        wchar_t buf[2048]{};
        int len = values_->getString(values_->ctx, key, buf, static_cast<int>(_countof(buf)));
        if (len < 0) return defaultValue;
        return std::wstring(buf, static_cast<size_t>(len));
    }

    uint32_t Color(const wchar_t* key, uint32_t defaultColor = 0xFFFFFFu) const {
        if (values_ && values_->structSize >= offsetof(EduModConfigValues, getColor) + sizeof(void*) && values_->getColor) {
            return values_->getColor(values_->ctx, key, defaultColor);
        }
        return static_cast<uint32_t>(Int(key, static_cast<int>(defaultColor)));
    }

    int Keybind(const wchar_t* key, int defaultVkCode = 0) const {
        if (values_ && values_->structSize >= offsetof(EduModConfigValues, getKeybind) + sizeof(void*) && values_->getKeybind) {
            return values_->getKeybind(values_->ctx, key, defaultVkCode);
        }
        return Int(key, defaultVkCode);
    }

private:
    const EduModConfigValues* values_;
};

} // namespace edumod
#endif
