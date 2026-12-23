#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <uxtheme.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "edu_mod_api.h"
#include "mod_manifest.h"

namespace {

constexpr const wchar_t* kMainWndClass = L"EduDllOptionMainWnd";
constexpr const wchar_t* kScrollPanelClass = L"EduDllOptionScrollPanel";
constexpr const wchar_t* kLauncherDlgClass = L"EduDllOptionLauncherDlg";
constexpr const wchar_t* kDirectUrlDlgClass = L"EduDllOptionDirectUrlDlg";
constexpr const wchar_t* kDefaultUwpAumid =
    L"Microsoft.MinecraftEducationEdition_8wekyb3d8bbwe!Microsoft.MinecraftEducationEdition";
constexpr const wchar_t* kDisabledSuffix = L".disabled";
constexpr const wchar_t* kLocalManifestName = L"mods_manifest.json";
constexpr const wchar_t* kDefaultManifestUrl =
    L"https://raw.githubusercontent.com/naoano0415/EducationDLL/main/mods_manifest.json";
constexpr const wchar_t* kEduDllVersion = L"1.3.0";
constexpr const wchar_t* kEduDllRepo = L"naoano0415/EducationDLL";

// Custom window messages for async background operations
constexpr UINT WM_APP_DOWNLOAD_PROGRESS = WM_APP + 10;
constexpr UINT WM_APP_DOWNLOAD_DONE = WM_APP + 11;
constexpr UINT WM_APP_MANIFEST_DONE = WM_APP + 12;
constexpr UINT WM_APP_SELF_UPDATE_CHECK_DONE = WM_APP + 13;
constexpr UINT WM_APP_SELF_UPDATE_DL_DONE = WM_APP + 14;
constexpr UINT WM_APP_SELF_UPDATE_PROGRESS = WM_APP + 15;

// Theme system (Light / Dark / System)
enum class ThemeMode {
    System = 0,
    Dark = 1,
    Light = 2,
};

struct ThemeColors {
    bool isDark = false;
    COLORREF bg = 0;
    COLORREF toolbar = 0;
    COLORREF surface = 0;
    COLORREF controlBg = 0;
    COLORREF controlHover = 0;
    COLORREF controlPress = 0;
    COLORREF listBg = 0;
    COLORREF border = 0;
    COLORREF borderSoft = 0;
    COLORREF textPrimary = 0;
    COLORREF textBody = 0;
    COLORREF textMuted = 0;
    COLORREF primary = 0;
    COLORREF primaryHov = 0;
    COLORREF launch = 0;
    COLORREF launchHov = 0;
    COLORREF danger = 0;
    COLORREF dangerBg = 0;
    COLORREF amber = 0;
    COLORREF amberBg = 0;
    COLORREF greenBg = 0;
    COLORREF greenFg = 0;
    COLORREF blueBg = 0;
    COLORREF blueFg = 0;
    COLORREF grayBg = 0;
    COLORREF disabledBtn = 0;
    COLORREF infoWarnFg = 0;
    COLORREF infoTipFg = 0;
    COLORREF infoNoteFg = 0;
};

ThemeColors MakeLightTheme() {
    ThemeColors c{};
    c.isDark       = false;
    c.bg           = RGB(241, 245, 249); // Slate 100
    c.toolbar      = RGB(255, 255, 255); // White
    c.surface      = RGB(255, 255, 255); // White
    c.controlBg    = RGB(248, 250, 252); // Slate 50
    c.controlHover = RGB(241, 245, 249); // Slate 100
    c.controlPress = RGB(226, 232, 240); // Slate 200
    c.listBg       = RGB(255, 255, 255); // White
    c.border       = RGB(203, 213, 225); // Slate 300
    c.borderSoft   = RGB(226, 232, 240); // Slate 200
    c.textPrimary  = RGB(15, 23, 42);    // Slate 900
    c.textBody     = RGB(51, 65, 85);    // Slate 700
    c.textMuted    = RGB(100, 116, 139); // Slate 500
    c.primary      = RGB(37, 99, 235);   // Blue 600
    c.primaryHov   = RGB(29, 78, 216);   // Blue 700
    c.launch       = RGB(22, 163, 74);   // Green 600
    c.launchHov    = RGB(21, 128, 61);   // Green 700
    c.danger       = RGB(220, 38, 38);   // Red 600
    c.dangerBg     = RGB(254, 226, 226); // Red 100
    c.amber        = RGB(217, 119, 6);   // Amber 600
    c.amberBg      = RGB(254, 243, 199); // Amber 100
    c.greenBg      = RGB(220, 252, 231); // Green 100
    c.greenFg      = RGB(21, 128, 61);   // Green 700
    c.blueBg       = RGB(219, 234, 254); // Blue 100
    c.blueFg       = RGB(29, 78, 216);   // Blue 700
    c.grayBg       = RGB(226, 232, 240); // Slate 200
    c.disabledBtn  = RGB(203, 213, 225); // Slate 300
    c.infoWarnFg   = RGB(146, 64, 14);
    c.infoTipFg    = RGB(22, 101, 52);
    c.infoNoteFg   = RGB(30, 64, 175);
    return c;
}

ThemeColors MakeDarkTheme() {
    ThemeColors c{};
    c.isDark       = true;
    c.bg           = RGB(15, 23, 42);    // Slate 900
    c.toolbar      = RGB(20, 30, 48);    // Deep Slate
    c.surface      = RGB(30, 41, 59);    // Slate 800
    c.controlBg    = RGB(39, 52, 73);    // Slate 750
    c.controlHover = RGB(51, 65, 85);    // Slate 700
    c.controlPress = RGB(71, 85, 105);   // Slate 600
    c.listBg       = RGB(22, 31, 48);    // Dark List
    c.border       = RGB(51, 65, 85);    // Slate 700
    c.borderSoft   = RGB(40, 52, 71);    // Subtle Divider
    c.textPrimary  = RGB(248, 250, 252); // Slate 50
    c.textBody     = RGB(203, 213, 225); // Slate 300
    c.textMuted    = RGB(148, 163, 184); // Slate 400
    c.primary      = RGB(59, 130, 246);  // Blue 500
    c.primaryHov   = RGB(37, 99, 235);   // Blue 600
    c.launch       = RGB(34, 197, 94);   // Green 500
    c.launchHov    = RGB(22, 163, 74);   // Green 600
    c.danger       = RGB(248, 113, 113); // Red 400
    c.dangerBg     = RGB(69, 26, 30);    // Deep Red
    c.amber        = RGB(251, 191, 36);  // Amber 400
    c.amberBg      = RGB(66, 44, 14);    // Deep Amber
    c.greenBg      = RGB(20, 62, 42);    // Deep Green
    c.greenFg      = RGB(74, 222, 128);  // Green 400
    c.blueBg       = RGB(23, 46, 86);    // Deep Blue
    c.blueFg       = RGB(147, 197, 253); // Blue 300
    c.grayBg       = RGB(51, 65, 85);    // Slate 700
    c.disabledBtn  = RGB(45, 55, 72);    // Muted Slate
    c.infoWarnFg   = RGB(253, 224, 71);
    c.infoTipFg    = RGB(134, 239, 172);
    c.infoNoteFg   = RGB(147, 197, 253);
    return c;
}

ThemeColors g_theme = MakeDarkTheme();

bool IsSystemDarkModeEnabled() {
    DWORD val = 1;
    DWORD cb = sizeof(val);
    if (RegGetValueW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme",
            RRF_RT_REG_DWORD,
            nullptr,
            &val,
            &cb) == ERROR_SUCCESS) {
        return (val == 0);
    }
    return true;
}

void ApplyWindowsDarkModePreference(bool dark) {
    HMODULE hUx = LoadLibraryW(L"uxtheme.dll");
    if (!hUx) return;
    using SetPreferredAppModeFn = int(WINAPI*)(int);
    using FlushMenuThemesFn = void(WINAPI*)();
    auto setPreferred = reinterpret_cast<SetPreferredAppModeFn>(GetProcAddress(hUx, MAKEINTRESOURCEA(135)));
    auto flushMenus = reinterpret_cast<FlushMenuThemesFn>(GetProcAddress(hUx, MAKEINTRESOURCEA(136)));
    // PreferredAppMode: 1 = AllowDark, 2 = ForceDark, 3 = ForceLight
    if (setPreferred) setPreferred(dark ? 2 : 3);
    if (flushMenus) flushMenus();
    FreeLibrary(hUx);
}

void ApplyDarkTitleBarAndScrollbars(HWND hwnd, bool dark) {
    if (!hwnd) return;
    BOOL useDark = dark ? TRUE : FALSE;
    // Attribute 20 (Windows 10 2004+ / Windows 11), fallback to 19 (Windows 10 1903/1909)
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark)))) {
        DwmSetWindowAttribute(hwnd, 19, &useDark, sizeof(useDark));
    }
    HMODULE hUx = LoadLibraryW(L"uxtheme.dll");
    if (hUx) {
        using AllowDarkModeForWindowFn = BOOL(WINAPI*)(HWND, BOOL);
        auto allowDark = reinterpret_cast<AllowDarkModeForWindowFn>(GetProcAddress(hUx, MAKEINTRESOURCEA(133)));
        if (allowDark) allowDark(hwnd, useDark);
        FreeLibrary(hUx);
    }
}

void ApplyControlTheme(HWND hwnd, const wchar_t* darkClass, const wchar_t* lightClass) {
    if (!hwnd) return;
    SetWindowTheme(hwnd, g_theme.isDark ? darkClass : lightClass, nullptr);
}

enum class ActiveTab {
    Installed = 0,
    Catalog = 1,
};

// Control IDs
enum ControlId : int {
    // Top toolbar
    IDC_BTN_ADD_MOD = 1002,
    IDC_BTN_OPEN_MODS = 1003,
    IDC_BTN_REFRESH = 1004,
    IDC_BTN_LAUNCHER_CFG = 1005,
    IDC_BTN_LAUNCH_MC = 1006,
    IDC_BTN_CHECK_UPDATE = 1018,
    IDC_BTN_THEME = 1019,

    // Tabs
    IDC_TAB_INSTALLED = 1008,
    IDC_TAB_CATALOG = 1009,
    IDC_MANIFEST_SRC_LABEL = 1050,

    // Installed tab controls
    IDC_SEARCH_EDIT = 1001,
    IDC_FILTER_COMBO = 1015,
    IDC_MOD_LIST = 1007,
    IDC_LEFT_HEADER = 1016,

    IDC_BTN_TOGGLE_MOD = 1010,
    IDC_BTN_DELETE_MOD = 1011,
    IDC_BTN_HOMEPAGE = 1012,
    IDC_BTN_OPEN_CUSTOM_CFG = 1013,
    IDC_BTN_OPEN_INI = 1014,
    IDC_BTN_UPDATE_INSTALLED = 1017,

    IDC_BTN_SAVE_CFG = 1020,
    IDC_BTN_RESET_CFG = 1021,
    IDC_STATUS_LABEL = 1022,
    IDC_CFG_STATUS_LABEL = 1023,

    // Catalog tab controls
    IDC_CAT_SEARCH = 1101,
    IDC_CAT_FILTER = 1102,
    IDC_CAT_REFRESH = 1103,
    IDC_CAT_DIRECT_URL = 1104,
    IDC_CAT_OPEN_MANIFEST = 1105,
    IDC_CAT_LIST = 1106,
    IDC_CAT_LEFT_HEADER = 1107,
    IDC_CAT_BTN_DOWNLOAD = 1110,
    IDC_CAT_BTN_HOMEPAGE = 1111,
    IDC_CAT_BTN_SHOW_LOCAL = 1112,
    IDC_CAT_PROGRESS = 1113,
    IDC_CAT_PROGRESS_LABEL = 1114,
    IDC_CAT_BTN_CANCEL_DL = 1115,

    // Context menu IDs
    IDM_CTX_TOGGLE = 1501,
    IDM_CTX_REVEAL = 1502,
    IDM_CTX_OPEN_INI = 1503,
    IDM_CTX_DELETE = 1504,

    // Dynamic config controls start at 2000
    IDC_DYNAMIC_BASE = 2000,
    // Dynamic browse / action buttons start at 4000
    IDC_DYNAMIC_BTN_BASE = 4000,

    // Launcher / Manifest settings dialog
    IDC_DLG_AUMID_EDIT = 5001,
    IDC_DLG_AUMID_DEFAULT = 5002,
    IDC_DLG_MANIFEST_EDIT = 5003,
    IDC_DLG_MANIFEST_CLEAR = 5004,
    IDC_DLG_MANIFEST_OPEN = 5005,
    IDC_DLG_OK = 5006,
    IDC_DLG_CANCEL = 5007,

    // Direct URL download dialog
    IDC_URL_EDIT = 5101,
    IDC_URL_FILENAME_EDIT = 5102,
    IDC_URL_OK = 5103,
    IDC_URL_CANCEL = 5104,
};

enum class ConfigItemType {
    Category,
    Bool,
    Int,
    IntSlider,
    Float,
    FloatSlider,
    String,
    Multiline,
    Choice,
    FilePath,
    Button,
    Color,
    Keybind,
    InfoText,
    Separator,
};

struct ConfigItem {
    ConfigItemType type = ConfigItemType::String;
    std::wstring key;
    std::wstring label;
    std::wstring description;
    bool boolVal = false;
    int intVal = 0;
    int intMin = 0;
    int intMax = 100;
    int intStep = 1;
    double floatVal = 0.0;
    double floatMin = 0.0;
    double floatMax = 100.0;
    double floatStep = 0.1;
    std::wstring strVal;
    int maxLen = 512;
    int heightLines = 4;
    std::vector<std::wstring> choices;
    int choiceIndex = 0;
    std::wstring fileFilter;
    bool isFolder = false;
    std::wstring buttonText;
    uint32_t colorVal = 0xFFFFFFu;
    bool colorIncludeAlpha = false;
    int vkCode = 0;
    int infoStyle = EDUMOD_INFO_NOTE;
};

struct ModEntry {
    std::wstring filePath;
    std::wstring fileName;
    std::wstring baseDllName;
    std::wstring stemName;
    bool enabled = true;

    bool hasGetInfo = false;
    bool hasRegisterConfig = false;
    bool hasSaveConfig = false;
    bool hasOnAction = false;
    bool hasResetConfig = false;
    bool hasOpenConfigWindow = false;
    bool hasInitHooks = false;

    bool hasApiInfo = false;
    std::wstring id;
    std::wstring name;
    std::wstring version;
    std::wstring author;
    std::wstring description;
    std::wstring homepage;
    std::wstring iconPath;
    uint32_t flags = 0;

    std::wstring iniPath;

    // Cross-reference with manifest
    int manifestIndex = -1;
    bool hasUpdate = false;

    // Cached declarative config & crash-isolation status
    std::vector<ConfigItem> cachedConfigItems;
    bool configSchemaLoaded = false;
    std::wstring probeError;

    bool SupportsApi() const {
        return hasGetInfo || hasRegisterConfig || hasOpenConfigWindow;
    }
    bool HasDeclarativeConfig() const {
        return hasRegisterConfig;
    }
    bool HasCustomDialog() const {
        return hasOpenConfigWindow;
    }
};

struct DynamicControlBinding {
    size_t itemIndex = 0;
    ConfigItemType type = ConfigItemType::String;
    HWND hwndMain = nullptr;   // Primary control (checkbox / edit / combo / trackbar / keybind btn)
    HWND hwndAux = nullptr;    // Secondary button/updown/value label/color picker btn
    HWND hwndExtra = nullptr;  // Color swatch or Keybind clear btn
    int mainCtrlId = 0;
    int auxCtrlId = 0;
    int extraCtrlId = 0;
    uint32_t colorVal = 0xFFFFFFu;
    int vkCode = 0;
    int sliderSteps = 100;
};

// State for interactive keybind capture
int g_listeningKeybindIndex = -1; // Index into g_app.dynamicBindings

std::wstring FormatVkKeyName(int vk) {
    if (vk <= 0) return L"なし (未割り当て)";
    switch (vk) {
        case VK_LBUTTON: return L"マウス左";
        case VK_RBUTTON: return L"マウス右";
        case VK_MBUTTON: return L"マウス中";
        case VK_XBUTTON1: return L"マウス X1";
        case VK_XBUTTON2: return L"マウス X2";
        case VK_BACK: return L"Backspace";
        case VK_TAB: return L"Tab";
        case VK_RETURN: return L"Enter";
        case VK_SHIFT: return L"Shift";
        case VK_LSHIFT: return L"左 Shift";
        case VK_RSHIFT: return L"右 Shift";
        case VK_CONTROL: return L"Ctrl";
        case VK_LCONTROL: return L"左 Ctrl";
        case VK_RCONTROL: return L"右 Ctrl";
        case VK_MENU: return L"Alt";
        case VK_LMENU: return L"左 Alt";
        case VK_RMENU: return L"右 Alt";
        case VK_CAPITAL: return L"Caps Lock";
        case VK_ESCAPE: return L"Esc";
        case VK_SPACE: return L"Space";
        case VK_PRIOR: return L"Page Up";
        case VK_NEXT: return L"Page Down";
        case VK_END: return L"End";
        case VK_HOME: return L"Home";
        case VK_LEFT: return L"←";
        case VK_UP: return L"↑";
        case VK_RIGHT: return L"→";
        case VK_DOWN: return L"↓";
        case VK_INSERT: return L"Insert";
        case VK_DELETE: return L"Delete";
        default: break;
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    }
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
    if (scan != 0) {
        wchar_t nameBuf[64]{};
        if (GetKeyNameTextW(static_cast<LONG>(scan << 16), nameBuf, static_cast<int>(_countof(nameBuf))) > 0) {
            return nameBuf;
        }
    }
    wchar_t hexBuf[32]{};
    std::swprintf(hexBuf, _countof(hexBuf), L"VK 0x%02X", vk);
    return hexBuf;
}

std::wstring FormatColorHex(uint32_t col, bool includeAlpha) {
    wchar_t buf[32]{};
    if (includeAlpha) {
        std::swprintf(buf, _countof(buf), L"#%08X", col);
    } else {
        std::swprintf(buf, _countof(buf), L"#%06X", col & 0xFFFFFFu);
    }
    return buf;
}

bool ParseColorHex(const std::wstring& s, bool includeAlpha, uint32_t& outCol) {
    std::wstring t;
    for (wchar_t c : s) {
        if (c == L'#' || iswspace(c)) continue;
        t.push_back(c);
    }
    if (t.empty()) return false;
    wchar_t* endPtr = nullptr;
    unsigned long val = wcstoul(t.c_str(), &endPtr, 16);
    if (!endPtr || *endPtr != L'\0') return false;
    if (includeAlpha) {
        outCol = static_cast<uint32_t>(val);
    } else {
        outCol = static_cast<uint32_t>(val & 0xFFFFFFu);
    }
    return true;
}

struct AsyncDownloadResult {
    bool ok = false;
    std::wstring modName;
    std::wstring fileName;
    std::wstring errMsg;
    bool canceled = false;
};

struct AsyncManifestResult {
    bool ok = false;
    bool silent = false;
    edudll::ModManifest manifest;
    std::wstring errMsg;
};

// Utility functions
std::wstring ToLower(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) {
        return static_cast<wchar_t>(towlower(c));
    });
    return s;
}

bool EndsWithNoCase(const std::wstring& s, const std::wstring& suffix) {
    if (s.size() < suffix.size()) return false;
    return ToLower(s.substr(s.size() - suffix.size())) == ToLower(suffix);
}

std::wstring GetExeDir() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(_countof(buf)));
    if (len == 0 || len >= _countof(buf)) return L"";
    std::wstring path(buf, len);
    size_t pos = path.find_last_of(L"\\/");
    return (pos != std::wstring::npos) ? path.substr(0, pos) : path;
}

bool FileExists(const std::wstring& path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

bool DirectoryExists(const std::wstring& path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

bool IsAbsolutePath(const std::wstring& p) {
    if (p.size() >= 2 && p[1] == L':') return true;
    if (p.size() >= 2 && ((p[0] == L'\\' && p[1] == L'\\') || (p[0] == L'/' && p[1] == L'/'))) return true;
    return false;
}

std::wstring WideTrim(const std::wstring& s) {
    size_t a = 0;
    while (a < s.size() && iswspace(s[a])) ++a;
    size_t b = s.size();
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
    return out;
}

std::wstring ReadIniString(const std::wstring& iniPath, const wchar_t* section, const wchar_t* key, const wchar_t* defVal) {
    wchar_t buf[MAX_PATH * 4]{};
    GetPrivateProfileStringW(section, key, defVal, buf, static_cast<DWORD>(_countof(buf)), iniPath.c_str());
    return std::wstring(buf);
}

std::wstring GetControlText(HWND hwnd) {
    if (!hwnd) return {};
    int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) return {};
    std::wstring s(static_cast<size_t>(len) + 1, L'\0');
    GetWindowTextW(hwnd, s.data(), len + 1);
    s.resize(static_cast<size_t>(len));
    return s;
}

std::vector<wchar_t> BuildWin32Filter(const std::wstring& filterStr) {
    std::vector<wchar_t> out;
    if (filterStr.empty()) {
        const wchar_t def[] = L"すべてのファイル (*.*)\0*.*\0";
        out.assign(def, def + _countof(def));
        return out;
    }
    for (wchar_t c : filterStr) {
        out.push_back(c == L'|' ? L'\0' : c);
    }
    if (out.empty() || out.back() != L'\0') out.push_back(L'\0');
    out.push_back(L'\0');
    return out;
}

// ============================================================================
// ModMenu API Host Bridge (C callbacks passed to Mod DLLs)
// ============================================================================

struct ConfigCollector {
    std::vector<ConfigItem> items;
};

void WINAPI Host_AddCategory(void* ctx, const wchar_t* title) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c) return;
    ConfigItem item;
    item.type = ConfigItemType::Category;
    item.label = title ? title : L"";
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddBool(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, int currentValue) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::Bool;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    item.boolVal = (currentValue != 0);
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddInt(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, int currentValue, int minVal, int maxVal, int step) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::Int;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    item.intVal = currentValue;
    item.intMin = minVal;
    item.intMax = maxVal;
    item.intStep = (step > 0) ? step : 1;
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddFloat(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, double currentValue, double minVal, double maxVal, double step) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::Float;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    item.floatVal = currentValue;
    item.floatMin = minVal;
    item.floatMax = maxVal;
    item.floatStep = (step > 0.0) ? step : 0.1;
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddString(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, const wchar_t* currentValue, int maxLen) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::String;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    item.strVal = currentValue ? currentValue : L"";
    item.maxLen = (maxLen > 0) ? maxLen : 512;
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddChoice(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, int currentIndex, const wchar_t* const* options, int optionCount) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::Choice;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    if (options && optionCount > 0) {
        for (int i = 0; i < optionCount; ++i) {
            item.choices.push_back(options[i] ? options[i] : L"");
        }
    }
    item.choiceIndex = currentIndex;
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddFilePath(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, const wchar_t* currentValue, const wchar_t* filter, int isFolder) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::FilePath;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    item.strVal = currentValue ? currentValue : L"";
    item.fileFilter = filter ? filter : L"";
    item.isFolder = (isFolder != 0);
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddButton(void* ctx, const wchar_t* actionKey, const wchar_t* label, const wchar_t* desc, const wchar_t* buttonText) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !actionKey) return;
    ConfigItem item;
    item.type = ConfigItemType::Button;
    item.key = actionKey;
    item.label = label ? label : L"";
    item.description = desc ? desc : L"";
    item.buttonText = buttonText ? buttonText : L"実行";
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddIntSlider(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, int currentValue, int minVal, int maxVal, int step) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::IntSlider;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    item.intVal = currentValue;
    item.intMin = minVal;
    item.intMax = (maxVal > minVal) ? maxVal : minVal + 1;
    item.intStep = (step > 0) ? step : 1;
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddFloatSlider(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, double currentValue, double minVal, double maxVal, double step) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::FloatSlider;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    item.floatVal = currentValue;
    item.floatMin = minVal;
    item.floatMax = (maxVal > minVal) ? maxVal : minVal + 1.0;
    item.floatStep = (step > 0.0) ? step : 0.05;
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddColor(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, uint32_t currentColor, int includeAlpha) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::Color;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    item.colorVal = currentColor;
    item.colorIncludeAlpha = (includeAlpha != 0);
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddKeybind(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, int currentVkCode) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::Keybind;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    item.vkCode = currentVkCode;
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddMultiline(void* ctx, const wchar_t* key, const wchar_t* label, const wchar_t* desc, const wchar_t* currentValue, int maxLen, int heightLines) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c || !key) return;
    ConfigItem item;
    item.type = ConfigItemType::Multiline;
    item.key = key;
    item.label = label ? label : key;
    item.description = desc ? desc : L"";
    item.strVal = currentValue ? currentValue : L"";
    item.maxLen = (maxLen > 0) ? maxLen : 2048;
    item.heightLines = (heightLines > 0) ? heightLines : 4;
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddInfoText(void* ctx, const wchar_t* title, const wchar_t* text, int style) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c) return;
    ConfigItem item;
    item.type = ConfigItemType::InfoText;
    item.label = title ? title : L"";
    item.description = text ? text : L"";
    item.infoStyle = style;
    c->items.push_back(std::move(item));
}

void WINAPI Host_AddSeparator(void* ctx) {
    auto* c = static_cast<ConfigCollector*>(ctx);
    if (!c) return;
    ConfigItem item;
    item.type = ConfigItemType::Separator;
    c->items.push_back(std::move(item));
}

struct ValueStore {
    std::map<std::wstring, bool> bools;
    std::map<std::wstring, int> ints;
    std::map<std::wstring, double> floats;
    std::map<std::wstring, std::wstring> strings;
    std::map<std::wstring, int> choices;
    std::map<std::wstring, uint32_t> colors;
    std::map<std::wstring, int> keybinds;
};

int WINAPI Values_GetBool(void* ctx, const wchar_t* key, int defaultValue) {
    auto* s = static_cast<ValueStore*>(ctx);
    if (!s || !key) return defaultValue;
    auto it = s->bools.find(key);
    return (it != s->bools.end()) ? (it->second ? 1 : 0) : defaultValue;
}

int WINAPI Values_GetInt(void* ctx, const wchar_t* key, int defaultValue) {
    auto* s = static_cast<ValueStore*>(ctx);
    if (!s || !key) return defaultValue;
    auto it = s->ints.find(key);
    return (it != s->ints.end()) ? it->second : defaultValue;
}

double WINAPI Values_GetFloat(void* ctx, const wchar_t* key, double defaultValue) {
    auto* s = static_cast<ValueStore*>(ctx);
    if (!s || !key) return defaultValue;
    auto it = s->floats.find(key);
    return (it != s->floats.end()) ? it->second : defaultValue;
}

int WINAPI Values_GetString(void* ctx, const wchar_t* key, wchar_t* outBuf, int outBufCap) {
    auto* s = static_cast<ValueStore*>(ctx);
    if (!s || !key || !outBuf || outBufCap <= 0) return -1;
    auto it = s->strings.find(key);
    if (it == s->strings.end()) return -1;
    wcsncpy_s(outBuf, static_cast<size_t>(outBufCap), it->second.c_str(), _TRUNCATE);
    return static_cast<int>(wcslen(outBuf));
}

int WINAPI Values_GetChoice(void* ctx, const wchar_t* key, int defaultValue) {
    auto* s = static_cast<ValueStore*>(ctx);
    if (!s || !key) return defaultValue;
    auto it = s->choices.find(key);
    return (it != s->choices.end()) ? it->second : defaultValue;
}

uint32_t WINAPI Values_GetColor(void* ctx, const wchar_t* key, uint32_t defaultColor) {
    auto* s = static_cast<ValueStore*>(ctx);
    if (!s || !key) return defaultColor;
    auto it = s->colors.find(key);
    return (it != s->colors.end()) ? it->second : defaultColor;
}

int WINAPI Values_GetKeybind(void* ctx, const wchar_t* key, int defaultVkCode) {
    auto* s = static_cast<ValueStore*>(ctx);
    if (!s || !key) return defaultVkCode;
    auto it = s->keybinds.find(key);
    return (it != s->keybinds.end()) ? it->second : defaultVkCode;
}

// ============================================================================
// Safe Mod Discovery & Out-of-Process Crash-Isolated DLL Invocation
// ============================================================================

namespace worker_ipc {

void WriteU32(std::ofstream& f, uint32_t v) {
    f.write(reinterpret_cast<const char*>(&v), sizeof(v));
}

void WriteI32(std::ofstream& f, int32_t v) {
    f.write(reinterpret_cast<const char*>(&v), sizeof(v));
}

void WriteF64(std::ofstream& f, double v) {
    f.write(reinterpret_cast<const char*>(&v), sizeof(v));
}

void WriteWStr(std::ofstream& f, const std::wstring& s) {
    uint32_t len = static_cast<uint32_t>(s.size());
    WriteU32(f, len);
    if (len > 0) {
        f.write(reinterpret_cast<const char*>(s.data()), static_cast<std::streamsize>(len * sizeof(wchar_t)));
    }
}

bool ReadU32(std::ifstream& f, uint32_t& v) {
    return static_cast<bool>(f.read(reinterpret_cast<char*>(&v), sizeof(v)));
}

bool ReadI32(std::ifstream& f, int32_t& v) {
    return static_cast<bool>(f.read(reinterpret_cast<char*>(&v), sizeof(v)));
}

bool ReadF64(std::ifstream& f, double& v) {
    return static_cast<bool>(f.read(reinterpret_cast<char*>(&v), sizeof(v)));
}

bool ReadWStr(std::ifstream& f, std::wstring& s) {
    uint32_t len = 0;
    if (!ReadU32(f, len) || len > 1024u * 1024u) return false;
    s.resize(len);
    if (len > 0) {
        if (!f.read(reinterpret_cast<char*>(s.data()), static_cast<std::streamsize>(len * sizeof(wchar_t)))) {
            return false;
        }
    }
    return true;
}

std::wstring MakeTempIpcPath(const wchar_t* tag) {
    static std::atomic<uint32_t> s_seq{ 0 };
    wchar_t tempDir[MAX_PATH * 2]{};
    GetTempPathW(static_cast<DWORD>(_countof(tempDir)), tempDir);
    uint32_t seq = ++s_seq;
    return std::wstring(tempDir) + L"edudll_ipc_" + tag + L"_" +
           std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(seq) + L".bin";
}

std::wstring GetSelfExePath() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(_countof(buf)));
    if (len == 0 || len >= _countof(buf)) return {};
    return std::wstring(buf, len);
}

bool RunSelfWorker(const std::wstring& args, DWORD timeoutMs, DWORD& outExitCode, bool& outTimedOut) {
    outExitCode = 0xFFFFFFFFu;
    outTimedOut = false;
    std::wstring exe = GetSelfExePath();
    if (exe.empty()) return false;

    std::wstring cmdLine = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(
        exe.c_str(),
        cmdLine.data(),
        nullptr,
        nullptr,
        FALSE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi);
    if (!ok) return false;

    DWORD wait = WaitForSingleObject(pi.hProcess, timeoutMs);
    if (wait == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &outExitCode);
    } else {
        outTimedOut = true;
        TerminateProcess(pi.hProcess, 0xDEAD0001u);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

} // namespace worker_ipc

// Pure SEH wrappers (no C++ objects with destructors inside __try)
HMODULE SehLoadLibraryW(const wchar_t* path, DWORD& outExceptionCode) {
    outExceptionCode = 0;
    __try {
        return LoadLibraryW(path);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outExceptionCode = GetExceptionCode();
        return nullptr;
    }
}

int SehCallGetInfo(EduMod_GetInfoFn fn, EduModInfo* info, DWORD& outExceptionCode) {
    outExceptionCode = 0;
    __try {
        return fn(info);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outExceptionCode = GetExceptionCode();
        return 0;
    }
}

int SehCallRegisterConfig(EduMod_RegisterConfigFn fn, const EduModConfigHost* host, void* ctx, DWORD& outExceptionCode) {
    outExceptionCode = 0;
    __try {
        return fn(host, ctx);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outExceptionCode = GetExceptionCode();
        return 0;
    }
}

int SehCallSaveConfig(EduMod_SaveConfigFn fn, const EduModConfigValues* values, wchar_t* errBuf, int errCap, DWORD& outExceptionCode) {
    outExceptionCode = 0;
    __try {
        return fn(values, errBuf, errCap);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outExceptionCode = GetExceptionCode();
        return 0;
    }
}

int SehCallResetConfig(EduMod_ResetConfigFn fn, wchar_t* errBuf, int errCap, DWORD& outExceptionCode) {
    outExceptionCode = 0;
    __try {
        return fn(errBuf, errCap);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outExceptionCode = GetExceptionCode();
        return 0;
    }
}

int SehCallOnAction(EduMod_OnActionFn fn, const wchar_t* actionKey, HWND parentHwnd, wchar_t* msgBuf, int msgCap, DWORD& outExceptionCode) {
    outExceptionCode = 0;
    __try {
        return fn(actionKey, parentHwnd, msgBuf, msgCap);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outExceptionCode = GetExceptionCode();
        return 0;
    }
}

int SehCallOpenConfigWindow(EduMod_OpenConfigWindowFn fn, HWND parentHwnd, const wchar_t* modsDir, DWORD& outExceptionCode) {
    outExceptionCode = 0;
    __try {
        return fn(parentHwnd, modsDir);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outExceptionCode = GetExceptionCode();
        return 0;
    }
}

std::wstring FormatExceptionCode(DWORD code) {
    wchar_t buf[32]{};
    std::swprintf(buf, _countof(buf), L"0x%08lX", code);
    return buf;
}

int RunWorkerProbeMode(const std::wstring& dllPath, const std::wstring& modsDir, const std::wstring& outFile) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);

    DWORD exc = 0;
    HMODULE hMod = SehLoadLibraryW(dllPath.c_str(), exc);
    if (!hMod) {
        std::ofstream f(outFile, std::ios::binary | std::ios::trunc);
        if (f) {
            worker_ipc::WriteU32(f, 0u); // failed
            std::wstring err = exc ? (L"DLL 読み込み中に例外が発生しました (" + FormatExceptionCode(exc) + L")")
                                   : (L"DLL の読み込みに失敗しました (error=" + std::to_wstring(GetLastError()) + L")");
            worker_ipc::WriteWStr(f, err);
        }
        ExitProcess(0);
    }

    bool hasApiInfo = false;
    EduModInfo info{};
    info.structSize = sizeof(EduModInfo);
    info.apiVersion = EDUMOD_API_VERSION;

    std::wstring probeErr;
    auto getInfo = reinterpret_cast<EduMod_GetInfoFn>(GetProcAddress(hMod, EDUMOD_SYM_GET_INFO));
    if (getInfo) {
        DWORD infoExc = 0;
        if (SehCallGetInfo(getInfo, &info, infoExc) != 0) {
            hasApiInfo = true;
        } else if (infoExc != 0) {
            probeErr = L"EduMod_GetInfo で例外が発生しました (" + FormatExceptionCode(infoExc) + L")";
        }
    }

    bool hasConfig = false;
    ConfigCollector collector;
    auto regFn = reinterpret_cast<EduMod_RegisterConfigFn>(GetProcAddress(hMod, EDUMOD_SYM_REGISTER_CONFIG));
    if (regFn) {
        EduModConfigHost host{};
        host.structSize = sizeof(EduModConfigHost);
        host.apiVersion = 1u;
        host.addCategory = Host_AddCategory;
        host.addBool = Host_AddBool;
        host.addInt = Host_AddInt;
        host.addFloat = Host_AddFloat;
        host.addString = Host_AddString;
        host.addChoice = Host_AddChoice;
        host.addFilePath = Host_AddFilePath;
        host.addButton = Host_AddButton;
        host.addIntSlider = Host_AddIntSlider;
        host.addFloatSlider = Host_AddFloatSlider;
        host.addColor = Host_AddColor;
        host.addKeybind = Host_AddKeybind;
        host.addMultiline = Host_AddMultiline;
        host.addInfoText = Host_AddInfoText;
        host.addSeparator = Host_AddSeparator;

        DWORD regExc = 0;
        if (SehCallRegisterConfig(regFn, &host, &collector, regExc) != 0) {
            hasConfig = true;
        } else if (regExc != 0) {
            if (!probeErr.empty()) probeErr += L" / ";
            probeErr += L"EduMod_RegisterConfig で例外が発生しました (" + FormatExceptionCode(regExc) + L")";
        }
    }

    (void)modsDir;
    {
        std::ofstream f(outFile, std::ios::binary | std::ios::trunc);
        if (f) {
            worker_ipc::WriteU32(f, 1u); // ok
            worker_ipc::WriteWStr(f, probeErr);
            worker_ipc::WriteU32(f, hasApiInfo ? 1u : 0u);
            if (hasApiInfo) {
                worker_ipc::WriteWStr(f, info.id);
                worker_ipc::WriteWStr(f, info.name);
                worker_ipc::WriteWStr(f, info.version);
                worker_ipc::WriteWStr(f, info.author);
                worker_ipc::WriteWStr(f, info.description);
                worker_ipc::WriteWStr(f, info.homepage);
                worker_ipc::WriteWStr(f, info.iconPath);
                worker_ipc::WriteU32(f, info.flags);
            }
            worker_ipc::WriteU32(f, hasConfig ? 1u : 0u);
            worker_ipc::WriteU32(f, static_cast<uint32_t>(collector.items.size()));
            for (const auto& it : collector.items) {
                worker_ipc::WriteU32(f, static_cast<uint32_t>(it.type));
                worker_ipc::WriteWStr(f, it.key);
                worker_ipc::WriteWStr(f, it.label);
                worker_ipc::WriteWStr(f, it.description);
                worker_ipc::WriteU32(f, it.boolVal ? 1u : 0u);
                worker_ipc::WriteI32(f, it.intVal);
                worker_ipc::WriteI32(f, it.intMin);
                worker_ipc::WriteI32(f, it.intMax);
                worker_ipc::WriteI32(f, it.intStep);
                worker_ipc::WriteF64(f, it.floatVal);
                worker_ipc::WriteF64(f, it.floatMin);
                worker_ipc::WriteF64(f, it.floatMax);
                worker_ipc::WriteF64(f, it.floatStep);
                worker_ipc::WriteWStr(f, it.strVal);
                worker_ipc::WriteI32(f, it.maxLen);
                worker_ipc::WriteI32(f, it.heightLines);
                worker_ipc::WriteU32(f, static_cast<uint32_t>(it.choices.size()));
                for (const auto& ch : it.choices) worker_ipc::WriteWStr(f, ch);
                worker_ipc::WriteI32(f, it.choiceIndex);
                worker_ipc::WriteWStr(f, it.fileFilter);
                worker_ipc::WriteU32(f, it.isFolder ? 1u : 0u);
                worker_ipc::WriteWStr(f, it.buttonText);
                worker_ipc::WriteU32(f, it.colorVal);
                worker_ipc::WriteU32(f, it.colorIncludeAlpha ? 1u : 0u);
                worker_ipc::WriteI32(f, it.vkCode);
                worker_ipc::WriteI32(f, it.infoStyle);
            }
            f.flush();
        }
    }

    // Intentionally exit without FreeLibrary so buggy DLL unload handlers cannot crash the worker.
    ExitProcess(0);
}

int RunWorkerSaveMode(const std::wstring& dllPath, const std::wstring& inFile, const std::wstring& outFile) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);

    ValueStore store;
    {
        std::ifstream f(inFile, std::ios::binary);
        if (!f) ExitProcess(2);
        uint32_t n = 0;
        if (worker_ipc::ReadU32(f, n)) {
            for (uint32_t i = 0; i < n; ++i) {
                std::wstring k; uint32_t v = 0;
                if (worker_ipc::ReadWStr(f, k) && worker_ipc::ReadU32(f, v)) store.bools[k] = (v != 0);
            }
        }
        if (worker_ipc::ReadU32(f, n)) {
            for (uint32_t i = 0; i < n; ++i) {
                std::wstring k; int32_t v = 0;
                if (worker_ipc::ReadWStr(f, k) && worker_ipc::ReadI32(f, v)) store.ints[k] = v;
            }
        }
        if (worker_ipc::ReadU32(f, n)) {
            for (uint32_t i = 0; i < n; ++i) {
                std::wstring k; double v = 0.0;
                if (worker_ipc::ReadWStr(f, k) && worker_ipc::ReadF64(f, v)) store.floats[k] = v;
            }
        }
        if (worker_ipc::ReadU32(f, n)) {
            for (uint32_t i = 0; i < n; ++i) {
                std::wstring k, v;
                if (worker_ipc::ReadWStr(f, k) && worker_ipc::ReadWStr(f, v)) store.strings[k] = v;
            }
        }
        if (worker_ipc::ReadU32(f, n)) {
            for (uint32_t i = 0; i < n; ++i) {
                std::wstring k; int32_t v = 0;
                if (worker_ipc::ReadWStr(f, k) && worker_ipc::ReadI32(f, v)) store.choices[k] = v;
            }
        }
        if (worker_ipc::ReadU32(f, n)) {
            for (uint32_t i = 0; i < n; ++i) {
                std::wstring k; uint32_t v = 0;
                if (worker_ipc::ReadWStr(f, k) && worker_ipc::ReadU32(f, v)) store.colors[k] = v;
            }
        }
        if (worker_ipc::ReadU32(f, n)) {
            for (uint32_t i = 0; i < n; ++i) {
                std::wstring k; int32_t v = 0;
                if (worker_ipc::ReadWStr(f, k) && worker_ipc::ReadI32(f, v)) store.keybinds[k] = v;
            }
        }
    }

    bool ok = false;
    std::wstring errMsg;
    DWORD exc = 0;
    HMODULE hMod = SehLoadLibraryW(dllPath.c_str(), exc);
    if (!hMod) {
        errMsg = exc ? (L"DLL 読み込み中に例外が発生しました (" + FormatExceptionCode(exc) + L")")
                     : (L"DLL の読み込みに失敗しました (error=" + std::to_wstring(GetLastError()) + L")");
    } else {
        auto saveFn = reinterpret_cast<EduMod_SaveConfigFn>(GetProcAddress(hMod, EDUMOD_SYM_SAVE_CONFIG));
        if (saveFn) {
            EduModConfigValues values{};
            values.structSize = sizeof(EduModConfigValues);
            values.apiVersion = 1u;
            values.ctx = &store;
            values.getBool = Values_GetBool;
            values.getInt = Values_GetInt;
            values.getFloat = Values_GetFloat;
            values.getString = Values_GetString;
            values.getChoice = Values_GetChoice;
            values.getColor = Values_GetColor;
            values.getKeybind = Values_GetKeybind;

            wchar_t errBuf[512]{};
            DWORD saveExc = 0;
            ok = (SehCallSaveConfig(saveFn, &values, errBuf, static_cast<int>(_countof(errBuf)), saveExc) != 0);
            if (!ok) {
                if (saveExc != 0) errMsg = L"EduMod_SaveConfig で例外が発生しました (" + FormatExceptionCode(saveExc) + L")";
                else errMsg = errBuf[0] ? std::wstring(errBuf) : L"設定の保存に失敗しました。";
            }
        } else {
            errMsg = L"EduMod_SaveConfig が見つかりませんでした。";
        }
    }

    {
        std::ofstream f(outFile, std::ios::binary | std::ios::trunc);
        if (f) {
            worker_ipc::WriteU32(f, ok ? 1u : 0u);
            worker_ipc::WriteWStr(f, errMsg);
            f.flush();
        }
    }
    ExitProcess(0);
}

int RunWorkerResetMode(const std::wstring& dllPath, const std::wstring& outFile) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);

    bool ok = false;
    std::wstring errMsg;
    DWORD exc = 0;
    HMODULE hMod = SehLoadLibraryW(dllPath.c_str(), exc);
    if (!hMod) {
        errMsg = exc ? (L"DLL 読み込み中に例外が発生しました (" + FormatExceptionCode(exc) + L")")
                     : (L"DLL の読み込みに失敗しました (error=" + std::to_wstring(GetLastError()) + L")");
    } else {
        auto resetFn = reinterpret_cast<EduMod_ResetConfigFn>(GetProcAddress(hMod, EDUMOD_SYM_RESET_CONFIG));
        if (resetFn) {
            wchar_t errBuf[512]{};
            DWORD resetExc = 0;
            ok = (SehCallResetConfig(resetFn, errBuf, static_cast<int>(_countof(errBuf)), resetExc) != 0);
            if (!ok) {
                if (resetExc != 0) errMsg = L"EduMod_ResetConfig で例外が発生しました (" + FormatExceptionCode(resetExc) + L")";
                else if (errBuf[0]) errMsg = errBuf;
            }
        } else {
            errMsg = L"EduMod_ResetConfig が見つかりませんでした。";
        }
    }

    {
        std::ofstream f(outFile, std::ios::binary | std::ios::trunc);
        if (f) {
            worker_ipc::WriteU32(f, ok ? 1u : 0u);
            worker_ipc::WriteWStr(f, errMsg);
            f.flush();
        }
    }
    ExitProcess(0);
}

void ProbeModExports(ModEntry& mod) {
    HMODULE hProbe = LoadLibraryExW(mod.filePath.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!hProbe) return;

    mod.hasGetInfo = GetProcAddress(hProbe, EDUMOD_SYM_GET_INFO) != nullptr;
    mod.hasRegisterConfig = GetProcAddress(hProbe, EDUMOD_SYM_REGISTER_CONFIG) != nullptr;
    mod.hasSaveConfig = GetProcAddress(hProbe, EDUMOD_SYM_SAVE_CONFIG) != nullptr;
    mod.hasOnAction = GetProcAddress(hProbe, EDUMOD_SYM_ON_ACTION) != nullptr;
    mod.hasResetConfig = GetProcAddress(hProbe, EDUMOD_SYM_RESET_CONFIG) != nullptr;
    mod.hasOpenConfigWindow = GetProcAddress(hProbe, EDUMOD_SYM_OPEN_CONFIG_WINDOW) != nullptr;
    mod.hasInitHooks = GetProcAddress(hProbe, "InitializeHooks") != nullptr;

    FreeLibrary(hProbe);
}

void QueryModInfo(ModEntry& mod, const std::wstring& modsDir) {
    mod.probeError.clear();
    mod.cachedConfigItems.clear();
    mod.configSchemaLoaded = false;

    if (!mod.hasGetInfo && !mod.hasRegisterConfig) return;

    std::wstring outFile = worker_ipc::MakeTempIpcPath(L"probe");
    std::wstring args = L"--worker-probe \"" + mod.filePath + L"\" \"" + modsDir + L"\" \"" + outFile + L"\"";
    DWORD exitCode = 0;
    bool timedOut = false;
    bool launched = worker_ipc::RunSelfWorker(args, 5000, exitCode, timedOut);

    if (!launched) {
        mod.probeError = L"隔離ワーカープロセスの起動に失敗しました。";
        DeleteFileW(outFile.c_str());
        return;
    }
    if (timedOut) {
        mod.probeError = L"この Mod DLL の読み込みがタイムアウトしました（DllMain でブロックしている可能性があります）。";
        DeleteFileW(outFile.c_str());
        return;
    }
    if (exitCode != 0) {
        mod.probeError = L"この Mod DLL の読み込み中にクラッシュを検出しました (コード: " + FormatExceptionCode(exitCode) +
                         L")。\noption.exe は保護されたため安全に続行しています。";
        DeleteFileW(outFile.c_str());
        return;
    }

    std::ifstream f(outFile, std::ios::binary);
    if (!f) {
        mod.probeError = L"Mod 情報の読み取り結果ファイルが見つかりませんでした。";
        DeleteFileW(outFile.c_str());
        return;
    }

    uint32_t okFlag = 0;
    if (!worker_ipc::ReadU32(f, okFlag) || okFlag == 0) {
        std::wstring err;
        worker_ipc::ReadWStr(f, err);
        mod.probeError = err.empty() ? L"Mod DLL の読み込みに失敗しました。" : err;
        f.close();
        DeleteFileW(outFile.c_str());
        return;
    }

    worker_ipc::ReadWStr(f, mod.probeError);

    uint32_t hasApiInfo = 0;
    if (worker_ipc::ReadU32(f, hasApiInfo) && hasApiInfo != 0) {
        std::wstring id, name, ver, author, desc, hp, icon;
        uint32_t flags = 0;
        if (worker_ipc::ReadWStr(f, id) &&
            worker_ipc::ReadWStr(f, name) &&
            worker_ipc::ReadWStr(f, ver) &&
            worker_ipc::ReadWStr(f, author) &&
            worker_ipc::ReadWStr(f, desc) &&
            worker_ipc::ReadWStr(f, hp) &&
            worker_ipc::ReadWStr(f, icon) &&
            worker_ipc::ReadU32(f, flags)) {
            mod.hasApiInfo = true;
            if (!id.empty()) mod.id = id;
            if (!name.empty()) mod.name = name;
            if (!ver.empty()) mod.version = ver;
            if (!author.empty()) mod.author = author;
            if (!desc.empty()) mod.description = desc;
            if (!hp.empty()) mod.homepage = hp;
            mod.flags = flags;
            if (!icon.empty()) {
                std::wstring candidate = IsAbsolutePath(icon) ? icon : (modsDir + L"\\" + icon);
                if (FileExists(candidate)) {
                    mod.iconPath = candidate;
                }
            }
        }
    }

    uint32_t hasConfig = 0;
    uint32_t itemCount = 0;
    if (worker_ipc::ReadU32(f, hasConfig) && worker_ipc::ReadU32(f, itemCount) && itemCount <= 2048u) {
        mod.configSchemaLoaded = (hasConfig != 0);
        for (uint32_t i = 0; i < itemCount; ++i) {
            ConfigItem it;
            uint32_t typeVal = 0, bVal = 0, chCount = 0, folderVal = 0, colAlpha = 0;
            if (!worker_ipc::ReadU32(f, typeVal)) break;
            it.type = static_cast<ConfigItemType>(typeVal);
            worker_ipc::ReadWStr(f, it.key);
            worker_ipc::ReadWStr(f, it.label);
            worker_ipc::ReadWStr(f, it.description);
            worker_ipc::ReadU32(f, bVal); it.boolVal = (bVal != 0);
            worker_ipc::ReadI32(f, it.intVal);
            worker_ipc::ReadI32(f, it.intMin);
            worker_ipc::ReadI32(f, it.intMax);
            worker_ipc::ReadI32(f, it.intStep);
            worker_ipc::ReadF64(f, it.floatVal);
            worker_ipc::ReadF64(f, it.floatMin);
            worker_ipc::ReadF64(f, it.floatMax);
            worker_ipc::ReadF64(f, it.floatStep);
            worker_ipc::ReadWStr(f, it.strVal);
            worker_ipc::ReadI32(f, it.maxLen);
            worker_ipc::ReadI32(f, it.heightLines);
            worker_ipc::ReadU32(f, chCount);
            if (chCount <= 512u) {
                for (uint32_t ci = 0; ci < chCount; ++ci) {
                    std::wstring ch;
                    if (worker_ipc::ReadWStr(f, ch)) it.choices.push_back(std::move(ch));
                }
            }
            worker_ipc::ReadI32(f, it.choiceIndex);
            worker_ipc::ReadWStr(f, it.fileFilter);
            worker_ipc::ReadU32(f, folderVal); it.isFolder = (folderVal != 0);
            worker_ipc::ReadWStr(f, it.buttonText);
            worker_ipc::ReadU32(f, it.colorVal);
            worker_ipc::ReadU32(f, colAlpha); it.colorIncludeAlpha = (colAlpha != 0);
            worker_ipc::ReadI32(f, it.vkCode);
            worker_ipc::ReadI32(f, it.infoStyle);
            mod.cachedConfigItems.push_back(std::move(it));
        }
    }

    f.close();
    DeleteFileW(outFile.c_str());
}

bool LoadModConfigSchema(const ModEntry& mod, std::vector<ConfigItem>& outItems) {
    outItems.clear();
    if (!mod.hasRegisterConfig) return false;
    if (mod.configSchemaLoaded) {
        outItems = mod.cachedConfigItems;
        return true;
    }
    return false;
}

bool SaveModConfigValues(const ModEntry& mod, ValueStore& store, std::wstring& outErr) {
    if (!mod.hasSaveConfig) {
        outErr = L"この Mod は設定の保存 (EduMod_SaveConfig) に対応していません。";
        return false;
    }

    std::wstring inFile = worker_ipc::MakeTempIpcPath(L"save_in");
    std::wstring outFile = worker_ipc::MakeTempIpcPath(L"save_out");

    {
        std::ofstream f(inFile, std::ios::binary | std::ios::trunc);
        if (!f) {
            outErr = L"一時設定ファイルの作成に失敗しました。";
            return false;
        }
        worker_ipc::WriteU32(f, static_cast<uint32_t>(store.bools.size()));
        for (const auto& kv : store.bools) { worker_ipc::WriteWStr(f, kv.first); worker_ipc::WriteU32(f, kv.second ? 1u : 0u); }
        worker_ipc::WriteU32(f, static_cast<uint32_t>(store.ints.size()));
        for (const auto& kv : store.ints) { worker_ipc::WriteWStr(f, kv.first); worker_ipc::WriteI32(f, kv.second); }
        worker_ipc::WriteU32(f, static_cast<uint32_t>(store.floats.size()));
        for (const auto& kv : store.floats) { worker_ipc::WriteWStr(f, kv.first); worker_ipc::WriteF64(f, kv.second); }
        worker_ipc::WriteU32(f, static_cast<uint32_t>(store.strings.size()));
        for (const auto& kv : store.strings) { worker_ipc::WriteWStr(f, kv.first); worker_ipc::WriteWStr(f, kv.second); }
        worker_ipc::WriteU32(f, static_cast<uint32_t>(store.choices.size()));
        for (const auto& kv : store.choices) { worker_ipc::WriteWStr(f, kv.first); worker_ipc::WriteI32(f, kv.second); }
        worker_ipc::WriteU32(f, static_cast<uint32_t>(store.colors.size()));
        for (const auto& kv : store.colors) { worker_ipc::WriteWStr(f, kv.first); worker_ipc::WriteU32(f, kv.second); }
        worker_ipc::WriteU32(f, static_cast<uint32_t>(store.keybinds.size()));
        for (const auto& kv : store.keybinds) { worker_ipc::WriteWStr(f, kv.first); worker_ipc::WriteI32(f, kv.second); }
        f.flush();
    }

    std::wstring args = L"--worker-save \"" + mod.filePath + L"\" \"" + inFile + L"\" \"" + outFile + L"\"";
    DWORD exitCode = 0;
    bool timedOut = false;
    bool launched = worker_ipc::RunSelfWorker(args, 8000, exitCode, timedOut);
    DeleteFileW(inFile.c_str());

    if (!launched || timedOut || exitCode != 0) {
        DeleteFileW(outFile.c_str());
        outErr = timedOut ? L"設定保存ワーカーがタイムアウトしました。"
                          : (L"設定保存中に Mod DLL がクラッシュしました (コード: " + FormatExceptionCode(exitCode) + L")");
        return false;
    }

    bool ok = false;
    {
        std::ifstream f(outFile, std::ios::binary);
        uint32_t okFlag = 0;
        if (f && worker_ipc::ReadU32(f, okFlag)) {
            ok = (okFlag != 0);
            worker_ipc::ReadWStr(f, outErr);
        } else {
            outErr = L"保存結果の読み取りに失敗しました。";
        }
    }
    DeleteFileW(outFile.c_str());
    return ok;
}

bool InvokeModAction(const ModEntry& mod, const std::wstring& actionKey, HWND parentHwnd, std::wstring& outMsg) {
    if (!mod.hasOnAction) return false;

    DWORD exc = 0;
    HMODULE hMod = SehLoadLibraryW(mod.filePath.c_str(), exc);
    if (!hMod) {
        if (exc != 0) outMsg = L"Mod DLL の読み込み中に例外が発生しました (" + FormatExceptionCode(exc) + L")";
        return false;
    }

    bool ok = false;
    auto actFn = reinterpret_cast<EduMod_OnActionFn>(GetProcAddress(hMod, EDUMOD_SYM_ON_ACTION));
    if (actFn) {
        wchar_t msgBuf[512]{};
        DWORD actExc = 0;
        ok = (SehCallOnAction(actFn, actionKey.c_str(), parentHwnd, msgBuf, static_cast<int>(_countof(msgBuf)), actExc) != 0);
        if (actExc != 0) {
            outMsg = L"アクション実行中に例外が発生しました (" + FormatExceptionCode(actExc) + L")";
        } else if (msgBuf[0]) {
            outMsg = msgBuf;
        }
    }

    FreeLibrary(hMod);
    return ok;
}

bool InvokeModReset(const ModEntry& mod, std::wstring& outErr) {
    if (!mod.hasResetConfig) return false;

    std::wstring outFile = worker_ipc::MakeTempIpcPath(L"reset");
    std::wstring args = L"--worker-reset \"" + mod.filePath + L"\" \"" + outFile + L"\"";
    DWORD exitCode = 0;
    bool timedOut = false;
    bool launched = worker_ipc::RunSelfWorker(args, 8000, exitCode, timedOut);

    if (!launched || timedOut || exitCode != 0) {
        DeleteFileW(outFile.c_str());
        outErr = timedOut ? L"初期化ワーカーがタイムアウトしました。"
                          : (L"初期化中に Mod DLL がクラッシュしました (コード: " + FormatExceptionCode(exitCode) + L")");
        return false;
    }

    bool ok = false;
    {
        std::ifstream f(outFile, std::ios::binary);
        uint32_t okFlag = 0;
        if (f && worker_ipc::ReadU32(f, okFlag)) {
            ok = (okFlag != 0);
            worker_ipc::ReadWStr(f, outErr);
        }
    }
    DeleteFileW(outFile.c_str());
    return ok;
}

bool InvokeModCustomWindow(const ModEntry& mod, HWND parentHwnd, const std::wstring& modsDir) {
    if (!mod.hasOpenConfigWindow) return false;

    DWORD exc = 0;
    HMODULE hMod = SehLoadLibraryW(mod.filePath.c_str(), exc);
    if (!hMod) return false;

    bool ok = false;
    auto openFn = reinterpret_cast<EduMod_OpenConfigWindowFn>(GetProcAddress(hMod, EDUMOD_SYM_OPEN_CONFIG_WINDOW));
    if (openFn) {
        DWORD openExc = 0;
        ok = (SehCallOpenConfigWindow(openFn, parentHwnd, modsDir.c_str(), openExc) != 0);
    }

    FreeLibrary(hMod);
    return ok;
}

std::vector<ModEntry> ScanMods(const std::wstring& modsDir) {
    std::vector<ModEntry> mods;
    WIN32_FIND_DATAW fd{};
    std::wstring pattern = modsDir + L"\\*";
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) {
        return mods;
    }

    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
        std::wstring fileName = fd.cFileName;
        bool isDll = EndsWithNoCase(fileName, L".dll");
        bool isDisabledDll = EndsWithNoCase(fileName, L".dll.disabled");
        if (!isDll && !isDisabledDll) continue;

        ModEntry m;
        m.fileName = fileName;
        m.filePath = modsDir + L"\\" + fileName;
        m.enabled = isDll;
        m.baseDllName = isDisabledDll
            ? fileName.substr(0, fileName.size() - wcslen(kDisabledSuffix))
            : fileName;
        m.stemName = m.baseDllName.substr(0, m.baseDllName.size() - 4);
        m.id = ToLower(m.stemName);
        m.name = m.stemName;
        m.version = L"-";
        m.author = L"不明";
        m.description = L"この Mod は EducationDLL ModMenu API に対応していません。";

        std::wstring candidateIni = modsDir + L"\\" + m.stemName + L".ini";
        if (FileExists(candidateIni)) {
            m.iniPath = candidateIni;
        }

        ProbeModExports(m);
        if (m.hasGetInfo || m.hasRegisterConfig) {
            QueryModInfo(m, modsDir);
        }

        mods.push_back(std::move(m));
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);

    std::sort(mods.begin(), mods.end(), [](const ModEntry& a, const ModEntry& b) {
        return ToLower(a.name) < ToLower(b.name);
    });
    return mods;
}

bool BrowseForFolder(HWND owner, const std::wstring& initialDir, std::wstring& outPath) {
    IFileDialog* pDlg = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pDlg));
    if (FAILED(hr) || !pDlg) return false;

    DWORD opts = 0;
    pDlg->GetOptions(&opts);
    pDlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);

    if (!initialDir.empty() && DirectoryExists(initialDir)) {
        IShellItem* pInit = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(initialDir.c_str(), nullptr, IID_PPV_ARGS(&pInit)))) {
            pDlg->SetFolder(pInit);
            pInit->Release();
        }
    }

    bool ok = false;
    if (SUCCEEDED(pDlg->Show(owner))) {
        IShellItem* pItem = nullptr;
        if (SUCCEEDED(pDlg->GetResult(&pItem)) && pItem) {
            PWSTR pszPath = nullptr;
            if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)) && pszPath) {
                outPath = pszPath;
                CoTaskMemFree(pszPath);
                ok = true;
            }
            pItem->Release();
        }
    }
    pDlg->Release();
    return ok;
}

// GDI+ helper: rounded rectangle path
void AddRoundRect(Gdiplus::GraphicsPath& path, Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL r) {
    Gdiplus::REAL d = r * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void DrawPillBadge(Gdiplus::Graphics& g, Gdiplus::REAL x, Gdiplus::REAL y, const std::wstring& text,
                   COLORREF bgColor, COLORREF fgColor, Gdiplus::REAL fontPx, Gdiplus::REAL& outRight) {
    Gdiplus::FontFamily ff(L"Yu Gothic UI");
    Gdiplus::Font font(&ff, fontPx, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::RectF measure;
    Gdiplus::StringFormat sf;
    sf.SetAlignment(Gdiplus::StringAlignmentCenter);
    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &measure);

    Gdiplus::REAL padX = fontPx * 0.65f;
    Gdiplus::REAL pillW = measure.Width + padX * 2.0f;
    Gdiplus::REAL pillH = fontPx + 8.0f;

    Gdiplus::GraphicsPath path;
    AddRoundRect(path, x, y, pillW, pillH, pillH * 0.5f);
    Gdiplus::SolidBrush bg(Gdiplus::Color(255, GetRValue(bgColor), GetGValue(bgColor), GetBValue(bgColor)));
    g.FillPath(&bg, &path);

    Gdiplus::SolidBrush fg(Gdiplus::Color(255, GetRValue(fgColor), GetGValue(fgColor), GetBValue(fgColor)));
    Gdiplus::RectF rf(x, y - 0.5f, pillW, pillH);
    g.DrawString(text.c_str(), -1, &font, rf, &sf, &fg);

    outRight = x + pillW;
}

int MeasureWrappedTextHeight(HDC hdc, HFONT hFont, const std::wstring& text, int width) {
    if (text.empty() || width <= 0) return 0;
    HFONT old = static_cast<HFONT>(SelectObject(hdc, hFont));
    RECT rc{ 0, 0, width, 0 };
    DrawTextW(hdc, text.c_str(), -1, &rc, DT_LEFT | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
    SelectObject(hdc, old);
    return static_cast<int>(rc.bottom - rc.top);
}

// ============================================================================
// Application State
// ============================================================================

struct AppState {
    HINSTANCE hInst = nullptr;
    HWND hwndMain = nullptr;
    UINT dpi = 96;
    ActiveTab activeTab = ActiveTab::Installed;

    std::wstring exeDir;
    std::wstring modsDir;
    std::wstring iniPath;
    std::wstring localManifestPath;

    // Fonts & Brushes
    HFONT hFontNormal = nullptr;
    HFONT hFontBold = nullptr;
    HFONT hFontTitle = nullptr;
    HFONT hFontSmall = nullptr;
    HFONT hFontBrand = nullptr;
    HBRUSH hBrBg = nullptr;
    HBRUSH hBrCard = nullptr;
    HBRUSH hBrToolbar = nullptr;
    HBRUSH hBrControl = nullptr;
    HBRUSH hBrList = nullptr;
    HBRUSH hBrInfoNote = nullptr;
    HBRUSH hBrInfoTip = nullptr;
    HBRUSH hBrInfoWarn = nullptr;

    ThemeMode themeMode = ThemeMode::System;
    bool launchedAfterUpdate = false;

    // Top toolbar controls
    HWND hwndBtnAdd = nullptr;
    HWND hwndBtnOpenMods = nullptr;
    HWND hwndBtnRefresh = nullptr;
    HWND hwndBtnCheckUpdate = nullptr;
    HWND hwndBtnTheme = nullptr;
    HWND hwndBtnLauncherCfg = nullptr;
    HWND hwndBtnLaunchMc = nullptr;

    // Self-update state
    bool checkingSelfUpdate = false;
    bool selfUpdateSilent = false;
    bool downloadingSelfUpdate = false;
    std::thread selfUpdateThread;

    // Tab bar controls
    HWND hwndTabInstalled = nullptr;
    HWND hwndTabCatalog = nullptr;
    HWND hwndManifestSrcLabel = nullptr;

    // Installed tab controls
    HWND hwndSearch = nullptr;
    HWND hwndFilterCombo = nullptr;
    HWND hwndLeftHeader = nullptr;
    HWND hwndModList = nullptr;

    HWND hwndBtnToggle = nullptr;
    HWND hwndBtnDelete = nullptr;
    HWND hwndBtnHomepage = nullptr;
    HWND hwndBtnCustomCfg = nullptr;
    HWND hwndBtnOpenIni = nullptr;
    HWND hwndBtnUpdateInstalled = nullptr;

    HWND hwndScrollPanel = nullptr;
    HWND hwndBtnSave = nullptr;
    HWND hwndBtnReset = nullptr;
    HWND hwndCfgStatus = nullptr;

    // Catalog tab controls
    HWND hwndCatSearch = nullptr;
    HWND hwndCatFilter = nullptr;
    HWND hwndCatRefresh = nullptr;
    HWND hwndCatDirectUrl = nullptr;
    HWND hwndCatOpenManifest = nullptr;
    HWND hwndCatLeftHeader = nullptr;
    HWND hwndCatList = nullptr;
    HWND hwndCatBtnDownload = nullptr;
    HWND hwndCatBtnHomepage = nullptr;
    HWND hwndCatBtnShowLocal = nullptr;
    HWND hwndCatProgress = nullptr;
    HWND hwndCatProgressLabel = nullptr;
    HWND hwndCatBtnCancelDl = nullptr;

    // Bottom status bar
    HWND hwndStatusLabel = nullptr;

    // Installed Data
    std::vector<ModEntry> allMods;
    std::vector<size_t> filteredIndices;
    int selectedModIndex = -1;
    bool updatingList = false;
    bool configDirty = false;
    bool populatingConfig = false;

    std::unique_ptr<Gdiplus::Image> currentIcon;
    std::vector<ConfigItem> currentConfigItems;
    std::vector<DynamicControlBinding> dynamicBindings;
    std::vector<HWND> dynamicAllControls;
    int scrollY = 0;
    int scrollContentHeight = 0;

    // Catalog Data
    edudll::ModManifest manifest;
    std::vector<size_t> catFilteredIndices;
    int selectedCatalogIndex = -1;
    std::vector<std::wstring> catCategories;
    bool loadingManifest = false;

    // Async download state
    std::atomic<bool> downloading{ false };
    std::atomic<bool> cancelDownload{ false };
    std::atomic<bool> shuttingDown{ false };
    std::wstring downloadingName;
    std::thread downloadThread;
    std::thread manifestThread;

    // Cached layout rects for painting
    RECT rcToolbar{};
    RECT rcTabBar{};
    RECT rcRightHeader{};
    RECT rcRightPanel{};
    RECT rcBottomSaveBar{};
    RECT rcCatRightCard{};
    RECT rcCatProgressCard{};

    int S(int px) const {
        return MulDiv(px, static_cast<int>(dpi), 96);
    }

    void RecreateThemeBrushes() {
        auto del = [](HBRUSH& b) {
            if (b) { DeleteObject(b); b = nullptr; }
        };
        del(hBrBg);
        del(hBrCard);
        del(hBrToolbar);
        del(hBrControl);
        del(hBrList);
        del(hBrInfoNote);
        del(hBrInfoTip);
        del(hBrInfoWarn);

        hBrBg = CreateSolidBrush(g_theme.bg);
        hBrCard = CreateSolidBrush(g_theme.surface);
        hBrToolbar = CreateSolidBrush(g_theme.toolbar);
        hBrControl = CreateSolidBrush(g_theme.controlBg);
        hBrList = CreateSolidBrush(g_theme.listBg);
        hBrInfoNote = CreateSolidBrush(g_theme.blueBg);
        hBrInfoTip = CreateSolidBrush(g_theme.greenBg);
        hBrInfoWarn = CreateSolidBrush(g_theme.amberBg);
    }

    void RecreateFonts() {
        auto del = [](HFONT& f) {
            if (f) { DeleteObject(f); f = nullptr; }
        };
        del(hFontNormal);
        del(hFontBold);
        del(hFontTitle);
        del(hFontSmall);
        del(hFontBrand);

        const wchar_t* face = L"Yu Gothic UI";
        hFontNormal = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, face);
        hFontBold = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, face);
        hFontTitle = CreateFontW(-S(18), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, face);
        hFontBrand = CreateFontW(-S(17), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, face);
        hFontSmall = CreateFontW(-S(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, face);
    }
};

AppState g_app;

void SetStatus(const std::wstring& msg) {
    if (g_app.hwndStatusLabel) {
        SetWindowTextW(g_app.hwndStatusLabel, msg.c_str());
    }
}

void SetCfgStatus(const std::wstring& msg, bool isDirtyWarning = false) {
    if (g_app.hwndCfgStatus) {
        SetWindowTextW(g_app.hwndCfgStatus, msg.c_str());
        InvalidateRect(g_app.hwndCfgStatus, nullptr, TRUE);
    }
    (void)isDirtyWarning;
}

void MarkConfigDirty(bool dirty) {
    if (g_app.populatingConfig) return;
    if (g_app.configDirty == dirty) return;
    g_app.configDirty = dirty;
    if (dirty) {
        SetCfgStatus(L"● 未保存の変更があります (Ctrl+S で保存)");
    } else {
        SetCfgStatus(L"");
    }
    if (g_app.hwndBtnSave) InvalidateRect(g_app.hwndBtnSave, nullptr, TRUE);
}

// Forward declarations
void UpdateRightPaneForSelection();
void UpdateCatalogDetailPane();
void PopulateModListView(const std::wstring& preserveBaseDllName = L"");
void PopulateCatalogListView(const std::wstring& preserveFileName = L"");
void RefreshMods(const std::wstring& preserveBaseDllName = L"");
void CrossReferenceManifest();
void LayoutMainWindow();
void StartDownload(const std::wstring& url, const std::wstring& fileName, const std::wstring& displayName, const std::wstring& expectedSha256);

void LoadThemeSetting() {
    std::wstring val = ToLower(WideTrim(ReadIniString(g_app.iniPath, L"UI", L"Theme", L"system")));
    if (val == L"dark") g_app.themeMode = ThemeMode::Dark;
    else if (val == L"light") g_app.themeMode = ThemeMode::Light;
    else g_app.themeMode = ThemeMode::System;

    bool useDark = (g_app.themeMode == ThemeMode::Dark) ||
                   (g_app.themeMode == ThemeMode::System && IsSystemDarkModeEnabled());
    g_theme = useDark ? MakeDarkTheme() : MakeLightTheme();
    ApplyWindowsDarkModePreference(useDark);
}

void SaveThemeSetting() {
    const wchar_t* val = (g_app.themeMode == ThemeMode::Dark) ? L"dark"
                       : (g_app.themeMode == ThemeMode::Light) ? L"light" : L"system";
    WritePrivateProfileStringW(L"UI", L"Theme", val, g_app.iniPath.c_str());
}

void ApplyThemeToListView(HWND hList) {
    if (!hList) return;
    ApplyControlTheme(hList, L"DarkMode_Explorer", L"Explorer");
    ListView_SetBkColor(hList, g_theme.listBg);
    ListView_SetTextBkColor(hList, g_theme.listBg);
    ListView_SetTextColor(hList, g_theme.textPrimary);
    HWND hHdr = ListView_GetHeader(hList);
    if (hHdr) {
        ApplyControlTheme(hHdr, L"DarkMode_ItemsView", L"Explorer");
        InvalidateRect(hHdr, nullptr, TRUE);
    }
    InvalidateRect(hList, nullptr, TRUE);
}

void ApplyThemeToDynamicControls() {
    for (HWND h : g_app.dynamicAllControls) {
        if (!h || !IsWindow(h)) continue;
        wchar_t cls[64]{};
        GetClassNameW(h, cls, static_cast<int>(_countof(cls)));
        if (_wcsicmp(cls, L"EDIT") == 0) {
            ApplyControlTheme(h, L"DarkMode_Explorer", L"Explorer");
        } else if (_wcsicmp(cls, L"COMBOBOX") == 0) {
            ApplyControlTheme(h, L"DarkMode_CFD", L"Explorer");
        } else if (_wcsicmp(cls, L"BUTTON") == 0) {
            LONG style = GetWindowLongW(h, GWL_STYLE);
            if ((style & BS_TYPEMASK) == BS_AUTOCHECKBOX || (style & BS_TYPEMASK) == BS_CHECKBOX) {
                ApplyControlTheme(h, L"DarkMode_Explorer", L"Explorer");
            } else if ((style & BS_TYPEMASK) != BS_OWNERDRAW) {
                ApplyControlTheme(h, L"DarkMode_Explorer", L"Explorer");
            }
        } else if (_wcsicmp(cls, TRACKBAR_CLASSW) == 0) {
            ApplyControlTheme(h, L"DarkMode_Explorer", L"Explorer");
        }
        InvalidateRect(h, nullptr, TRUE);
    }
}

void ApplyThemeToApp() {
    bool useDark = (g_app.themeMode == ThemeMode::Dark) ||
                   (g_app.themeMode == ThemeMode::System && IsSystemDarkModeEnabled());
    g_theme = useDark ? MakeDarkTheme() : MakeLightTheme();
    ApplyWindowsDarkModePreference(useDark);
    g_app.RecreateThemeBrushes();

    if (g_app.hwndMain) {
        ApplyDarkTitleBarAndScrollbars(g_app.hwndMain, useDark);
        if (g_app.hwndBtnTheme) {
            SetWindowTextW(g_app.hwndBtnTheme, useDark ? L"☀ ライト" : L"🌙 ダーク");
        }
        ApplyThemeToListView(g_app.hwndModList);
        ApplyThemeToListView(g_app.hwndCatList);
        ApplyControlTheme(g_app.hwndSearch, L"DarkMode_Explorer", L"Explorer");
        ApplyControlTheme(g_app.hwndCatSearch, L"DarkMode_Explorer", L"Explorer");
        ApplyControlTheme(g_app.hwndFilterCombo, L"DarkMode_CFD", L"Explorer");
        ApplyControlTheme(g_app.hwndCatFilter, L"DarkMode_CFD", L"Explorer");
        ApplyControlTheme(g_app.hwndScrollPanel, L"DarkMode_Explorer", L"Explorer");
        ApplyThemeToDynamicControls();
        RedrawWindow(g_app.hwndMain, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
}

bool ConfirmDiscardDirtyChanges() {
    if (!g_app.configDirty) return true;
    int res = MessageBoxW(
        g_app.hwndMain,
        L"現在の Mod に未保存の変更があります。\n変更を破棄して続行しますか？",
        L"EducationDLL - 未保存の変更",
        MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
    if (res == IDYES) {
        g_app.configDirty = false;
        SetCfgStatus(L"");
        return true;
    }
    return false;
}

// ============================================================================
// Scroll Panel Helpers
// ============================================================================

void UpdateScrollBar() {
    if (!g_app.hwndScrollPanel) return;
    RECT rc{};
    GetClientRect(g_app.hwndScrollPanel, &rc);
    int viewH = std::max(1, static_cast<int>(rc.bottom - rc.top));
    int maxScroll = std::max(0, g_app.scrollContentHeight - viewH);
    if (g_app.scrollY > maxScroll) g_app.scrollY = maxScroll;
    if (g_app.scrollY < 0) g_app.scrollY = 0;

    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = std::max(0, g_app.scrollContentHeight - 1);
    si.nPage = static_cast<UINT>(viewH);
    si.nPos = g_app.scrollY;
    SetScrollInfo(g_app.hwndScrollPanel, SB_VERT, &si, TRUE);
}

void ScrollPanelTo(int newY) {
    if (!g_app.hwndScrollPanel) return;
    RECT rc{};
    GetClientRect(g_app.hwndScrollPanel, &rc);
    int viewH = std::max(1, static_cast<int>(rc.bottom - rc.top));
    int maxScroll = std::max(0, g_app.scrollContentHeight - viewH);
    newY = std::max(0, std::min(newY, maxScroll));
    int dy = g_app.scrollY - newY;
    if (dy != 0) {
        g_app.scrollY = newY;
        ScrollWindowEx(g_app.hwndScrollPanel, 0, dy, nullptr, nullptr, nullptr, nullptr,
                       SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
        UpdateScrollBar();
    }
}

void ClearDynamicConfigControls() {
    g_listeningKeybindIndex = -1;
    for (HWND h : g_app.dynamicAllControls) {
        if (h && IsWindow(h)) {
            DestroyWindow(h);
        }
    }
    g_app.dynamicAllControls.clear();
    g_app.dynamicBindings.clear();
    g_app.scrollY = 0;
    g_app.scrollContentHeight = 0;
    UpdateScrollBar();
}

void BuildDynamicConfigControls() {
    g_app.populatingConfig = true;
    ClearDynamicConfigControls();
    if (!g_app.hwndScrollPanel) {
        g_app.populatingConfig = false;
        return;
    }

    RECT rc{};
    GetClientRect(g_app.hwndScrollPanel, &rc);
    int panelW = std::max(g_app.S(260), static_cast<int>(rc.right - rc.left) - g_app.S(20));
    int padX = g_app.S(18);
    int y = g_app.S(14);
    int ctrlW = panelW - padX * 2;

    HDC hdcMeasure = GetDC(g_app.hwndScrollPanel);

    auto addCtrl = [&](HWND h, HFONT font = nullptr) {
        if (h) {
            SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : g_app.hFontNormal), TRUE);
            g_app.dynamicAllControls.push_back(h);
        }
        return h;
    };

    if (g_app.selectedModIndex < 0 || g_app.selectedModIndex >= static_cast<int>(g_app.allMods.size())) {
        std::wstring msg =
            L"左の一覧から Mod を選択すると、詳細情報と設定が表示されます。\n\n"
            L"ヒント:\n"
            L"・ 「+ DLL追加」または .dll ファイルのドラッグ＆ドロップで導入できます。\n"
            L"・ 上の「Mod を探す」タブからマニフェスト登録済みの Mod を直接ダウンロードできます。";
        int h = std::max(g_app.S(80), MeasureWrappedTextHeight(hdcMeasure, g_app.hFontNormal, msg, ctrlW) + g_app.S(10));
        addCtrl(CreateWindowExW(0, L"STATIC", msg.c_str(),
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            padX, y + g_app.S(16), ctrlW, h,
            g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
        ReleaseDC(g_app.hwndScrollPanel, hdcMeasure);
        g_app.scrollContentHeight = y + h + g_app.S(36);
        UpdateScrollBar();
        g_app.populatingConfig = false;
        return;
    }

    const ModEntry& mod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];

    if (!mod.probeError.empty()) {
        std::wstring warnText = L"⚠ " + mod.probeError;
        int wh = std::max(g_app.S(42), MeasureWrappedTextHeight(hdcMeasure, g_app.hFontSmall, warnText, ctrlW - g_app.S(16)) + g_app.S(14));
        HWND hWarn = addCtrl(CreateWindowExW(WS_EX_STATICEDGE, L"STATIC", warnText.c_str(),
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            padX, y, ctrlW, wh,
            g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontSmall);
        SetWindowLongPtrW(hWarn, GWLP_USERDATA, static_cast<LONG_PTR>(EDUMOD_INFO_WARNING + 100));
        y += wh + g_app.S(14);
    }

    if (!mod.HasDeclarativeConfig()) {
        std::wstring msg;
        if (mod.HasCustomDialog()) {
            msg = L"この Mod は独自の設定画面 (EduMod_OpenConfigWindow) を提供しています。\n"
                  L"上の「カスタム設定画面を開く...」ボタンをクリックして設定を開いてください。";
        } else if (!mod.iniPath.empty()) {
            msg = L"この Mod は EducationDLL ModMenu API に対応していませんが、設定ファイルが見つかりました:\n" +
                  mod.iniPath + L"\n\n上の「.ini を開く」ボタンから直接編集できます。";
        } else {
            msg = L"この Mod は EducationDLL ModMenu API に対応していません。\n"
                  L"Mod 開発者は EducationDLL/include/edu_mod_api.h をインクルードして\n"
                  L"EduMod_GetInfo / EduMod_RegisterConfig / EduMod_SaveConfig をエクスポートすることで、\n"
                  L"この画面に設定 UI を表示できます。";
        }
        int h = std::max(g_app.S(80), MeasureWrappedTextHeight(hdcMeasure, g_app.hFontNormal, msg, ctrlW) + g_app.S(10));
        addCtrl(CreateWindowExW(0, L"STATIC", msg.c_str(),
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            padX, y + g_app.S(12), ctrlW, h,
            g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
        ReleaseDC(g_app.hwndScrollPanel, hdcMeasure);
        g_app.scrollContentHeight = y + h + g_app.S(32);
        UpdateScrollBar();
        g_app.populatingConfig = false;
        return;
    }

    if (g_app.currentConfigItems.empty()) {
        addCtrl(CreateWindowExW(0, L"STATIC", L"この Mod には設定項目がありません。",
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            padX, y + g_app.S(12), ctrlW, g_app.S(30),
            g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
        ReleaseDC(g_app.hwndScrollPanel, hdcMeasure);
        g_app.scrollContentHeight = y + g_app.S(60);
        UpdateScrollBar();
        g_app.populatingConfig = false;
        return;
    }

    int nextCtrlId = IDC_DYNAMIC_BASE;
    int nextBtnId = IDC_DYNAMIC_BTN_BASE;

    for (size_t i = 0; i < g_app.currentConfigItems.size(); ++i) {
        const ConfigItem& item = g_app.currentConfigItems[i];
        DynamicControlBinding binding;
        binding.itemIndex = i;
        binding.type = item.type;

        if (item.type == ConfigItemType::Category) {
            if (i > 0) y += g_app.S(14);
            // Blue left accent marker + bold title
            addCtrl(CreateWindowExW(0, L"STATIC", L"",
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y + g_app.S(3), g_app.S(3), g_app.S(16),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX + g_app.S(8), y, ctrlW - g_app.S(8), g_app.S(22),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(24);
            addCtrl(CreateWindowExW(0, L"STATIC", L"",
                WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
                padX, y, ctrlW, g_app.S(2),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
            y += g_app.S(12);
            continue;
        }

        if (item.type == ConfigItemType::Bool) {
            binding.mainCtrlId = nextCtrlId++;
            binding.hwndMain = addCtrl(CreateWindowExW(0, L"BUTTON", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                padX, y, ctrlW, g_app.S(24),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            SendMessageW(binding.hwndMain, BM_SETCHECK, item.boolVal ? BST_CHECKED : BST_UNCHECKED, 0);
            y += g_app.S(26);
        } else if (item.type == ConfigItemType::Int) {
            std::wstring lbl = item.label + L" (" + std::to_wstring(item.intMin) + L" 〜 " + std::to_wstring(item.intMax) + L")";
            addCtrl(CreateWindowExW(0, L"STATIC", lbl.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(22);

            binding.mainCtrlId = nextCtrlId++;
            int editW = std::min(ctrlW, g_app.S(160));
            binding.hwndMain = addCtrl(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", std::to_wstring(item.intVal).c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                padX, y, editW, g_app.S(27),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            HWND hUpDown = addCtrl(CreateWindowExW(0, UPDOWN_CLASSW, nullptr,
                WS_CHILD | WS_VISIBLE | UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS,
                0, 0, 0, 0,
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
            SendMessageW(hUpDown, UDM_SETBUDDY, reinterpret_cast<WPARAM>(binding.hwndMain), 0);
            SendMessageW(hUpDown, UDM_SETRANGE32, static_cast<WPARAM>(item.intMin), static_cast<LPARAM>(item.intMax));
            SendMessageW(hUpDown, UDM_SETPOS32, 0, static_cast<LPARAM>(item.intVal));
            binding.hwndAux = hUpDown;
            y += g_app.S(31);
        } else if (item.type == ConfigItemType::Float) {
            wchar_t rangeBuf[128]{};
            std::swprintf(rangeBuf, _countof(rangeBuf), L" (%.2f 〜 %.2f)", item.floatMin, item.floatMax);
            std::wstring lbl = item.label + rangeBuf;
            addCtrl(CreateWindowExW(0, L"STATIC", lbl.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(22);

            wchar_t valBuf[64]{};
            std::swprintf(valBuf, _countof(valBuf), L"%.4g", item.floatVal);
            binding.mainCtrlId = nextCtrlId++;
            int editW = std::min(ctrlW, g_app.S(160));
            binding.hwndMain = addCtrl(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", valBuf,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                padX, y, editW, g_app.S(27),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            y += g_app.S(31);
        } else if (item.type == ConfigItemType::String) {
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(22);

            binding.mainCtrlId = nextCtrlId++;
            binding.hwndMain = addCtrl(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", item.strVal.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                padX, y, ctrlW, g_app.S(27),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            SendMessageW(binding.hwndMain, EM_SETLIMITTEXT, static_cast<WPARAM>(item.maxLen), 0);
            y += g_app.S(31);
        } else if (item.type == ConfigItemType::Choice) {
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(22);

            binding.mainCtrlId = nextCtrlId++;
            int comboW = std::min(ctrlW, g_app.S(320));
            binding.hwndMain = addCtrl(CreateWindowExW(0, L"COMBOBOX", nullptr,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                padX, y, comboW, g_app.S(220),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            for (const auto& opt : item.choices) {
                SendMessageW(binding.hwndMain, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(opt.c_str()));
            }
            if (!item.choices.empty()) {
                int sel = std::max(0, std::min(item.choiceIndex, static_cast<int>(item.choices.size()) - 1));
                SendMessageW(binding.hwndMain, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
            }
            y += g_app.S(32);
        } else if (item.type == ConfigItemType::FilePath) {
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(22);

            int btnW = g_app.S(84);
            int gap = g_app.S(8);
            int editW = std::max(g_app.S(100), ctrlW - btnW - gap);

            binding.mainCtrlId = nextCtrlId++;
            binding.hwndMain = addCtrl(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", item.strVal.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                padX, y, editW, g_app.S(27),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));

            binding.auxCtrlId = nextBtnId++;
            binding.hwndAux = addCtrl(CreateWindowExW(0, L"BUTTON", L"参照...",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                padX + editW + gap, y, btnW, g_app.S(27),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.auxCtrlId)),
                g_app.hInst, nullptr));
            y += g_app.S(31);
        } else if (item.type == ConfigItemType::Button) {
            if (!item.label.empty()) {
                addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                    WS_CHILD | WS_VISIBLE | SS_LEFT,
                    padX, y, ctrlW, g_app.S(20),
                    g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
                y += g_app.S(22);
            }
            binding.auxCtrlId = nextBtnId++;
            binding.hwndAux = addCtrl(CreateWindowExW(0, L"BUTTON", item.buttonText.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                padX, y, std::min(ctrlW, g_app.S(230)), g_app.S(29),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.auxCtrlId)),
                g_app.hInst, nullptr));
            y += g_app.S(33);
        } else if (item.type == ConfigItemType::IntSlider) {
            int val = std::max(item.intMin, std::min(item.intVal, item.intMax));
            std::wstring lbl = item.label + L" (" + std::to_wstring(item.intMin) + L" 〜 " + std::to_wstring(item.intMax) + L")";
            addCtrl(CreateWindowExW(0, L"STATIC", lbl.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(22);

            int valW = g_app.S(64);
            int sliderW = std::max(g_app.S(120), ctrlW - valW - g_app.S(10));
            binding.mainCtrlId = nextCtrlId++;
            binding.hwndMain = addCtrl(CreateWindowExW(0, TRACKBAR_CLASSW, nullptr,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS,
                padX, y, sliderW, g_app.S(28),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            int steps = std::max(1, (item.intMax - item.intMin) / item.intStep);
            binding.sliderSteps = steps;
            SendMessageW(binding.hwndMain, TBM_SETRANGEMIN, FALSE, 0);
            SendMessageW(binding.hwndMain, TBM_SETRANGEMAX, TRUE, static_cast<LPARAM>(steps));
            int pos = std::max(0, std::min(steps, (val - item.intMin) / item.intStep));
            SendMessageW(binding.hwndMain, TBM_SETPOS, TRUE, static_cast<LPARAM>(pos));
            SendMessageW(binding.hwndMain, TBM_SETTICFREQ, static_cast<WPARAM>(std::max(1, steps / 10)), 0);

            binding.hwndAux = addCtrl(CreateWindowExW(0, L"STATIC", std::to_wstring(val).c_str(),
                WS_CHILD | WS_VISIBLE | SS_RIGHT,
                padX + sliderW + g_app.S(8), y + g_app.S(5), valW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(32);
        } else if (item.type == ConfigItemType::FloatSlider) {
            double val = std::max(item.floatMin, std::min(item.floatVal, item.floatMax));
            wchar_t rangeBuf[128]{};
            std::swprintf(rangeBuf, _countof(rangeBuf), L" (%.2f 〜 %.2f)", item.floatMin, item.floatMax);
            std::wstring lbl = item.label + rangeBuf;
            addCtrl(CreateWindowExW(0, L"STATIC", lbl.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(22);

            int valW = g_app.S(72);
            int sliderW = std::max(g_app.S(120), ctrlW - valW - g_app.S(10));
            int steps = static_cast<int>(std::round((item.floatMax - item.floatMin) / item.floatStep));
            steps = std::max(1, std::min(1000, steps));
            binding.sliderSteps = steps;

            binding.mainCtrlId = nextCtrlId++;
            binding.hwndMain = addCtrl(CreateWindowExW(0, TRACKBAR_CLASSW, nullptr,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
                padX, y, sliderW, g_app.S(28),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            SendMessageW(binding.hwndMain, TBM_SETRANGEMIN, FALSE, 0);
            SendMessageW(binding.hwndMain, TBM_SETRANGEMAX, TRUE, static_cast<LPARAM>(steps));
            double norm = (val - item.floatMin) / (item.floatMax - item.floatMin);
            int pos = std::max(0, std::min(steps, static_cast<int>(std::round(norm * steps))));
            SendMessageW(binding.hwndMain, TBM_SETPOS, TRUE, static_cast<LPARAM>(pos));

            wchar_t valBuf[64]{};
            std::swprintf(valBuf, _countof(valBuf), L"%.2f", val);
            binding.hwndAux = addCtrl(CreateWindowExW(0, L"STATIC", valBuf,
                WS_CHILD | WS_VISIBLE | SS_RIGHT,
                padX + sliderW + g_app.S(8), y + g_app.S(5), valW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(32);
        } else if (item.type == ConfigItemType::Color) {
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(22);

            binding.colorVal = item.colorVal;
            int swatchW = g_app.S(42);
            int btnW = g_app.S(98);
            int editW = g_app.S(110);
            int gap = g_app.S(8);

            binding.extraCtrlId = nextBtnId++;
            binding.hwndExtra = addCtrl(CreateWindowExW(0, L"BUTTON", L"",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                padX, y, swatchW, g_app.S(27),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.extraCtrlId)),
                g_app.hInst, nullptr));

            binding.mainCtrlId = nextCtrlId++;
            binding.hwndMain = addCtrl(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT",
                FormatColorHex(item.colorVal, item.colorIncludeAlpha).c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                padX + swatchW + gap, y, editW, g_app.S(27),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));

            binding.auxCtrlId = nextBtnId++;
            binding.hwndAux = addCtrl(CreateWindowExW(0, L"BUTTON", L"色を選択...",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                padX + swatchW + gap + editW + gap, y, btnW, g_app.S(27),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.auxCtrlId)),
                g_app.hInst, nullptr));
            y += g_app.S(32);
        } else if (item.type == ConfigItemType::Keybind) {
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(22);

            binding.vkCode = item.vkCode;
            int btnW = std::min(ctrlW - g_app.S(82), g_app.S(180));
            int clearW = g_app.S(72);
            binding.auxCtrlId = nextBtnId++;
            binding.hwndMain = addCtrl(CreateWindowExW(0, L"BUTTON", FormatVkKeyName(item.vkCode).c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                padX, y, btnW, g_app.S(28),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.auxCtrlId)),
                g_app.hInst, nullptr));
            binding.hwndAux = binding.hwndMain;

            binding.extraCtrlId = nextBtnId++;
            binding.hwndExtra = addCtrl(CreateWindowExW(0, L"BUTTON", L"クリア",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                padX + btnW + g_app.S(8), y, clearW, g_app.S(28),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.extraCtrlId)),
                g_app.hInst, nullptr));
            y += g_app.S(33);
        } else if (item.type == ConfigItemType::Multiline) {
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(22);

            int boxH = g_app.S(std::max(44, item.heightLines * 20 + 8));
            binding.mainCtrlId = nextCtrlId++;
            binding.hwndMain = addCtrl(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", item.strVal.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL,
                padX, y, ctrlW, boxH,
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            SendMessageW(binding.hwndMain, EM_SETLIMITTEXT, static_cast<WPARAM>(item.maxLen), 0);
            y += boxH + g_app.S(6);
        } else if (item.type == ConfigItemType::InfoText) {
            std::wstring prefix = (item.infoStyle == EDUMOD_INFO_WARNING) ? L"⚠ "
                                : (item.infoStyle == EDUMOD_INFO_TIP ? L"💡 " : L"ℹ ");
            std::wstring fullText = item.label.empty()
                ? (prefix + item.description)
                : (prefix + item.label + (item.description.empty() ? L"" : (L"\n" + item.description)));
            int h = std::max(g_app.S(26), MeasureWrappedTextHeight(hdcMeasure, g_app.hFontSmall, fullText, ctrlW - g_app.S(16)) + g_app.S(12));
            HWND hInfo = addCtrl(CreateWindowExW(WS_EX_STATICEDGE, L"STATIC", fullText.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, h,
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontSmall);
            SetWindowLongPtrW(hInfo, GWLP_USERDATA, static_cast<LONG_PTR>(item.infoStyle + 100));
            y += h + g_app.S(10);
            continue;
        } else if (item.type == ConfigItemType::Separator) {
            y += g_app.S(4);
            addCtrl(CreateWindowExW(0, L"STATIC", L"",
                WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
                padX, y, ctrlW, g_app.S(2),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
            y += g_app.S(10);
            continue;
        }

        if (!item.description.empty()) {
            int descW = std::max(g_app.S(120), ctrlW - g_app.S(4));
            int descH = std::max(g_app.S(18), MeasureWrappedTextHeight(hdcMeasure, g_app.hFontSmall, item.description, descW) + g_app.S(4));
            addCtrl(CreateWindowExW(0, L"STATIC", item.description.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX + g_app.S(2), y, descW, descH,
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontSmall);
            y += descH + g_app.S(10);
        } else {
            y += g_app.S(8);
        }

        g_app.dynamicBindings.push_back(binding);
    }

    ReleaseDC(g_app.hwndScrollPanel, hdcMeasure);
    ApplyThemeToDynamicControls();
    g_app.scrollContentHeight = y + g_app.S(16);
    UpdateScrollBar();
    g_app.populatingConfig = false;
}

// ============================================================================
// Manifest Cross-Reference & Status Helpers
// ============================================================================

int FindInstalledIndexForManifest(const edudll::ManifestModEntry& entry) {
    std::wstring targetFile = ToLower(entry.fileName);
    std::wstring targetId = ToLower(entry.id);
    for (size_t i = 0; i < g_app.allMods.size(); ++i) {
        const auto& m = g_app.allMods[i];
        if (ToLower(m.baseDllName) == targetFile) return static_cast<int>(i);
        if (!targetId.empty() && ToLower(m.id) == targetId) return static_cast<int>(i);
    }
    return -1;
}

void CrossReferenceManifest() {
    for (auto& m : g_app.allMods) {
        m.manifestIndex = -1;
        m.hasUpdate = false;
    }

    std::set<std::wstring> catSet;
    for (size_t i = 0; i < g_app.manifest.mods.size(); ++i) {
        const auto& me = g_app.manifest.mods[i];
        if (!me.category.empty()) catSet.insert(me.category);

        int instIdx = FindInstalledIndexForManifest(me);
        if (instIdx >= 0) {
            auto& m = g_app.allMods[static_cast<size_t>(instIdx)];
            m.manifestIndex = static_cast<int>(i);
            if (!m.version.empty() && m.version != L"-" && !me.version.empty()) {
                if (edudll::CompareVersions(m.version, me.version) < 0) {
                    m.hasUpdate = true;
                }
            }
        }
    }

    // Update category filter combobox
    std::vector<std::wstring> newCats(catSet.begin(), catSet.end());
    if (newCats != g_app.catCategories && g_app.hwndCatFilter) {
        std::wstring curSel;
        int idx = static_cast<int>(SendMessageW(g_app.hwndCatFilter, CB_GETCURSEL, 0, 0));
        if (idx > 0 && idx - 1 < static_cast<int>(g_app.catCategories.size())) {
            curSel = g_app.catCategories[static_cast<size_t>(idx - 1)];
        }
        g_app.catCategories = newCats;
        SendMessageW(g_app.hwndCatFilter, CB_RESETCONTENT, 0, 0);
        SendMessageW(g_app.hwndCatFilter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"すべてのカテゴリ"));
        int restoreIdx = 0;
        for (size_t i = 0; i < g_app.catCategories.size(); ++i) {
            SendMessageW(g_app.hwndCatFilter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(g_app.catCategories[i].c_str()));
            if (g_app.catCategories[i] == curSel) restoreIdx = static_cast<int>(i + 1);
        }
        SendMessageW(g_app.hwndCatFilter, CB_SETCURSEL, static_cast<WPARAM>(restoreIdx), 0);
    }

    // Update manifest source label
    if (g_app.hwndManifestSrcLabel) {
        std::wstring srcTxt;
        if (g_app.manifest.mods.empty() && g_app.manifest.source.empty()) {
            srcTxt = L"マニフェスト未読み込み";
        } else if (g_app.manifest.isRemote) {
            srcTxt = L"リモート: " + g_app.manifest.source;
        } else {
            srcTxt = L"ローカル: " + std::wstring(kLocalManifestName);
        }
        if (!g_app.manifest.updatedAt.empty()) {
            srcTxt += L" (" + g_app.manifest.updatedAt + L")";
        }
        SetWindowTextW(g_app.hwndManifestSrcLabel, srcTxt.c_str());
    }

    if (g_app.hwndTabCatalog) {
        InvalidateRect(g_app.hwndTabCatalog, nullptr, TRUE);
    }
    if (g_app.hwndTabInstalled) {
        InvalidateRect(g_app.hwndTabInstalled, nullptr, TRUE);
    }
}

void UpdateRightPaneForSelection() {
    g_app.currentIcon.reset();
    g_app.currentConfigItems.clear();
    g_app.configDirty = false;
    SetCfgStatus(L"");

    bool hasSel = (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size()));
    bool showInstalled = (g_app.activeTab == ActiveTab::Installed);

    if (!hasSel) {
        ShowWindow(g_app.hwndBtnToggle, SW_HIDE);
        ShowWindow(g_app.hwndBtnDelete, SW_HIDE);
        ShowWindow(g_app.hwndBtnHomepage, SW_HIDE);
        ShowWindow(g_app.hwndBtnCustomCfg, SW_HIDE);
        ShowWindow(g_app.hwndBtnOpenIni, SW_HIDE);
        ShowWindow(g_app.hwndBtnUpdateInstalled, SW_HIDE);
        EnableWindow(g_app.hwndBtnSave, FALSE);
        EnableWindow(g_app.hwndBtnReset, FALSE);
        BuildDynamicConfigControls();
        InvalidateRect(g_app.hwndMain, &g_app.rcRightHeader, TRUE);
        return;
    }

    const ModEntry& mod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];

    if (!mod.iconPath.empty() && FileExists(mod.iconPath)) {
        auto img = std::make_unique<Gdiplus::Image>(mod.iconPath.c_str());
        if (img && img->GetLastStatus() == Gdiplus::Ok) {
            g_app.currentIcon = std::move(img);
        }
    }

    SetWindowTextW(g_app.hwndBtnToggle, mod.enabled ? L"無効にする" : L"有効にする");
    if (showInstalled) {
        ShowWindow(g_app.hwndBtnToggle, SW_SHOW);
        ShowWindow(g_app.hwndBtnDelete, SW_SHOW);
        ShowWindow(g_app.hwndBtnHomepage, mod.homepage.empty() ? SW_HIDE : SW_SHOW);
        ShowWindow(g_app.hwndBtnCustomCfg, mod.HasCustomDialog() ? SW_SHOW : SW_HIDE);
        ShowWindow(g_app.hwndBtnOpenIni, mod.iniPath.empty() ? SW_HIDE : SW_SHOW);
        ShowWindow(g_app.hwndBtnUpdateInstalled, mod.hasUpdate ? SW_SHOW : SW_HIDE);
    }

    if (mod.HasDeclarativeConfig()) {
        LoadModConfigSchema(mod, g_app.currentConfigItems);
    }

    EnableWindow(g_app.hwndBtnSave, (mod.HasDeclarativeConfig() && mod.hasSaveConfig) ? TRUE : FALSE);
    EnableWindow(g_app.hwndBtnReset, mod.hasResetConfig ? TRUE : FALSE);
    if (g_app.hwndBtnSave) InvalidateRect(g_app.hwndBtnSave, nullptr, TRUE);

    BuildDynamicConfigControls();
    InvalidateRect(g_app.hwndMain, &g_app.rcRightHeader, TRUE);
}

void UpdateCatalogDetailPane() {
    bool showCat = (g_app.activeTab == ActiveTab::Catalog);
    bool hasSel = (g_app.selectedCatalogIndex >= 0 &&
                   g_app.selectedCatalogIndex < static_cast<int>(g_app.manifest.mods.size()));

    if (!hasSel || !showCat) {
        ShowWindow(g_app.hwndCatBtnDownload, SW_HIDE);
        ShowWindow(g_app.hwndCatBtnHomepage, SW_HIDE);
        ShowWindow(g_app.hwndCatBtnShowLocal, SW_HIDE);
        InvalidateRect(g_app.hwndMain, &g_app.rcCatRightCard, TRUE);
        return;
    }

    const auto& entry = g_app.manifest.mods[static_cast<size_t>(g_app.selectedCatalogIndex)];
    int instIdx = FindInstalledIndexForManifest(entry);
    bool isInstalled = (instIdx >= 0);
    bool hasUpdate = false;
    if (isInstalled) {
        const auto& m = g_app.allMods[static_cast<size_t>(instIdx)];
        if (!m.version.empty() && m.version != L"-" && !entry.version.empty() &&
            edudll::CompareVersions(m.version, entry.version) < 0) {
            hasUpdate = true;
        }
    }

    const wchar_t* btnText = L"ダウンロードして導入";
    if (hasUpdate) btnText = L"最新版に更新";
    else if (isInstalled) btnText = L"再ダウンロード";

    SetWindowTextW(g_app.hwndCatBtnDownload, btnText);
    EnableWindow(g_app.hwndCatBtnDownload, g_app.downloading.load() ? FALSE : TRUE);
    ShowWindow(g_app.hwndCatBtnDownload, SW_SHOW);
    InvalidateRect(g_app.hwndCatBtnDownload, nullptr, TRUE);
    ShowWindow(g_app.hwndCatBtnHomepage, entry.homepage.empty() ? SW_HIDE : SW_SHOW);
    ShowWindow(g_app.hwndCatBtnShowLocal, isInstalled ? SW_SHOW : SW_HIDE);

    InvalidateRect(g_app.hwndMain, &g_app.rcCatRightCard, TRUE);
}

void PopulateModListView(const std::wstring& preserveBaseDllName) {
    g_app.updatingList = true;
    ListView_DeleteAllItems(g_app.hwndModList);
    g_app.filteredIndices.clear();

    std::wstring query = ToLower(WideTrim(GetControlText(g_app.hwndSearch)));
    int filterMode = static_cast<int>(SendMessageW(g_app.hwndFilterCombo, CB_GETCURSEL, 0, 0));
    // 0: すべて, 1: 有効のみ, 2: 無効のみ, 3: API対応, 4: 更新あり

    int enabledCount = 0;
    int updateCount = 0;
    for (const auto& m : g_app.allMods) {
        if (m.enabled) ++enabledCount;
        if (m.hasUpdate) ++updateCount;
    }

    std::wstring headerText = L"インストール済み Mod (" + std::to_wstring(enabledCount) +
                              L" / " + std::to_wstring(g_app.allMods.size()) + L" 有効";
    if (updateCount > 0) {
        headerText += L"・" + std::to_wstring(updateCount) + L" 件更新あり";
    }
    headerText += L")";
    SetWindowTextW(g_app.hwndLeftHeader, headerText.c_str());

    int selectRow = -1;
    for (size_t i = 0; i < g_app.allMods.size(); ++i) {
        const ModEntry& m = g_app.allMods[i];
        if (filterMode == 1 && !m.enabled) continue;
        if (filterMode == 2 && m.enabled) continue;
        if (filterMode == 3 && !m.SupportsApi()) continue;
        if (filterMode == 4 && !m.hasUpdate) continue;

        if (!query.empty()) {
            bool match = ToLower(m.name).find(query) != std::wstring::npos ||
                         ToLower(m.id).find(query) != std::wstring::npos ||
                         ToLower(m.fileName).find(query) != std::wstring::npos ||
                         ToLower(m.author).find(query) != std::wstring::npos;
            if (!match) continue;
        }

        int row = static_cast<int>(g_app.filteredIndices.size());
        g_app.filteredIndices.push_back(i);

        LVITEMW lvi{};
        lvi.mask = LVIF_TEXT | LVIF_PARAM;
        lvi.iItem = row;
        lvi.iSubItem = 0;
        lvi.pszText = const_cast<LPWSTR>(m.name.c_str());
        lvi.lParam = static_cast<LPARAM>(i);
        ListView_InsertItem(g_app.hwndModList, &lvi);

        ListView_SetItemText(g_app.hwndModList, row, 1, const_cast<LPWSTR>(m.version.c_str()));

        std::wstring cfgType = L"-";
        if (m.HasDeclarativeConfig()) cfgType = L"API";
        else if (m.HasCustomDialog()) cfgType = L"独自";
        else if (!m.iniPath.empty()) cfgType = L"INI";
        ListView_SetItemText(g_app.hwndModList, row, 2, const_cast<LPWSTR>(cfgType.c_str()));

        std::wstring stText = m.hasUpdate ? L"更新" : (m.enabled ? L"有効" : L"無効");
        ListView_SetItemText(g_app.hwndModList, row, 3, const_cast<LPWSTR>(stText.c_str()));

        ListView_SetCheckState(g_app.hwndModList, row, m.enabled ? TRUE : FALSE);

        if (!preserveBaseDllName.empty() && ToLower(m.baseDllName) == ToLower(preserveBaseDllName)) {
            selectRow = row;
        }
    }

    if (selectRow < 0 && !g_app.filteredIndices.empty()) {
        selectRow = 0;
    }

    g_app.updatingList = false;

    if (selectRow >= 0) {
        ListView_SetItemState(g_app.hwndModList, selectRow, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        g_app.selectedModIndex = static_cast<int>(g_app.filteredIndices[static_cast<size_t>(selectRow)]);
    } else {
        g_app.selectedModIndex = -1;
    }
    UpdateRightPaneForSelection();
    if (g_app.hwndTabInstalled) InvalidateRect(g_app.hwndTabInstalled, nullptr, TRUE);
}

void PopulateCatalogListView(const std::wstring& preserveFileName) {
    ListView_DeleteAllItems(g_app.hwndCatList);
    g_app.catFilteredIndices.clear();

    std::wstring query = ToLower(WideTrim(GetControlText(g_app.hwndCatSearch)));
    int catSel = static_cast<int>(SendMessageW(g_app.hwndCatFilter, CB_GETCURSEL, 0, 0));
    std::wstring filterCat;
    if (catSel > 0 && catSel - 1 < static_cast<int>(g_app.catCategories.size())) {
        filterCat = g_app.catCategories[static_cast<size_t>(catSel - 1)];
    }

    std::wstring headerText = L"カタログ Mod (" + std::to_wstring(g_app.manifest.mods.size()) + L" 件)";
    SetWindowTextW(g_app.hwndCatLeftHeader, headerText.c_str());

    int selectRow = -1;
    for (size_t i = 0; i < g_app.manifest.mods.size(); ++i) {
        const auto& e = g_app.manifest.mods[i];
        if (!filterCat.empty() && e.category != filterCat) continue;
        if (!query.empty()) {
            bool match = ToLower(e.name).find(query) != std::wstring::npos ||
                         ToLower(e.id).find(query) != std::wstring::npos ||
                         ToLower(e.description).find(query) != std::wstring::npos ||
                         ToLower(e.author).find(query) != std::wstring::npos ||
                         ToLower(e.category).find(query) != std::wstring::npos;
            if (!match) {
                for (const auto& t : e.tags) {
                    if (ToLower(t).find(query) != std::wstring::npos) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }

        int row = static_cast<int>(g_app.catFilteredIndices.size());
        g_app.catFilteredIndices.push_back(i);

        LVITEMW lvi{};
        lvi.mask = LVIF_TEXT | LVIF_PARAM;
        lvi.iItem = row;
        lvi.iSubItem = 0;
        lvi.pszText = const_cast<LPWSTR>(e.name.c_str());
        lvi.lParam = static_cast<LPARAM>(i);
        ListView_InsertItem(g_app.hwndCatList, &lvi);

        std::wstring verDisp = e.version.empty() ? L"最新" : e.version;
        ListView_SetItemText(g_app.hwndCatList, row, 1, const_cast<LPWSTR>(verDisp.c_str()));
        ListView_SetItemText(g_app.hwndCatList, row, 2, const_cast<LPWSTR>(e.category.c_str()));

        int instIdx = FindInstalledIndexForManifest(e);
        std::wstring st = L"未導入";
        if (instIdx >= 0) {
            const auto& m = g_app.allMods[static_cast<size_t>(instIdx)];
            if (!m.version.empty() && m.version != L"-" && !e.version.empty() &&
                edudll::CompareVersions(m.version, e.version) < 0) {
                st = L"更新あり";
            } else {
                st = L"導入済み";
            }
        }
        ListView_SetItemText(g_app.hwndCatList, row, 3, const_cast<LPWSTR>(st.c_str()));

        if (!preserveFileName.empty() && ToLower(e.fileName) == ToLower(preserveFileName)) {
            selectRow = row;
        }
    }

    if (selectRow < 0 && !g_app.catFilteredIndices.empty()) {
        selectRow = 0;
    }

    if (selectRow >= 0) {
        ListView_SetItemState(g_app.hwndCatList, selectRow, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        g_app.selectedCatalogIndex = static_cast<int>(g_app.catFilteredIndices[static_cast<size_t>(selectRow)]);
    } else {
        g_app.selectedCatalogIndex = -1;
    }
    UpdateCatalogDetailPane();
}

void RefreshMods(const std::wstring& preserveBaseDllName) {
    std::wstring keep = preserveBaseDllName;
    if (keep.empty() && g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
        keep = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)].baseDllName;
    }
    g_app.allMods = ScanMods(g_app.modsDir);
    CrossReferenceManifest();
    PopulateModListView(keep);
    std::wstring keepCat;
    if (g_app.selectedCatalogIndex >= 0 && g_app.selectedCatalogIndex < static_cast<int>(g_app.manifest.mods.size())) {
        keepCat = g_app.manifest.mods[static_cast<size_t>(g_app.selectedCatalogIndex)].fileName;
    }
    PopulateCatalogListView(keepCat);
}

void LoadLocalManifestNow() {
    edudll::ModManifest m;
    std::wstring err;
    if (edudll::LoadManifestFromFile(g_app.localManifestPath, m, err)) {
        g_app.manifest = std::move(m);
    } else {
        g_app.manifest = {};
    }
    CrossReferenceManifest();
    PopulateCatalogListView();
}

void RefreshManifestAsync(bool forceShowError) {
    if (g_app.loadingManifest) return;
    std::wstring remoteUrl = WideTrim(ReadIniString(g_app.iniPath, L"Manifest", L"Url", L""));
    if (remoteUrl.empty()) {
        remoteUrl = kDefaultManifestUrl;
    }

    if (g_app.manifestThread.joinable()) {
        g_app.manifestThread.join();
    }
    g_app.loadingManifest = true;
    EnableWindow(g_app.hwndCatRefresh, FALSE);
    SetStatus(L"ネットワークから最新マニフェスト & バージョンを取得中...");

    g_app.manifestThread = std::thread([hwnd = g_app.hwndMain, remoteUrl, forceShowError]() {
        auto* res = new AsyncManifestResult();
        res->silent = !forceShowError;
        res->ok = edudll::LoadManifestFromUrl(remoteUrl, res->manifest, res->errMsg);
        if (res->ok && !g_app.shuttingDown.load()) {
            edudll::ResolveManifestLatestReleases(res->manifest, &g_app.shuttingDown);
        }
        if (g_app.shuttingDown.load() || !PostMessageW(hwnd, WM_APP_MANIFEST_DONE, 0, reinterpret_cast<LPARAM>(res))) {
            delete res;
        }
    });
}

// ============================================================================
// Async DLL Download
// ============================================================================

void StartDownload(const std::wstring& url, const std::wstring& fileName, const std::wstring& displayName, const std::wstring& expectedSha256) {
    if (g_app.downloading.load()) {
        MessageBoxW(g_app.hwndMain, L"現在別のダウンロードを実行中です。完了またはキャンセルしてからお試しください。",
            L"EducationDLL - ダウンロード", MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (!edudll::IsSafeDllFileName(fileName)) {
        MessageBoxW(g_app.hwndMain, L"保存先のファイル名が不正です (.dll で終わるファイル名を指定してください)。",
            L"EducationDLL - ダウンロード", MB_OK | MB_ICONWARNING);
        return;
    }

    if (g_app.downloadThread.joinable()) {
        g_app.downloadThread.join();
    }

    std::wstring destPath = g_app.modsDir + L"\\" + fileName;
    if (FileExists(destPath)) {
        int res = MessageBoxW(g_app.hwndMain,
            (L"「" + fileName + L"」はすでに mods フォルダに存在します。\n上書き（更新）しますか？").c_str(),
            L"EducationDLL - ダウンロード確認", MB_YESNO | MB_ICONQUESTION);
        if (res != IDYES) return;
    }

    // Switch to Catalog tab so progress is clearly visible
    if (g_app.activeTab != ActiveTab::Catalog) {
        if (!ConfirmDiscardDirtyChanges()) return;
        g_app.activeTab = ActiveTab::Catalog;
        LayoutMainWindow();
    }

    g_app.downloading.store(true);
    g_app.cancelDownload.store(false);
    g_app.downloadingName = displayName;
    EnableWindow(g_app.hwndCatBtnDownload, FALSE);
    InvalidateRect(g_app.hwndCatBtnDownload, nullptr, TRUE);
    EnableWindow(g_app.hwndCatDirectUrl, FALSE);
    EnableWindow(g_app.hwndCatBtnCancelDl, TRUE);
    SendMessageW(g_app.hwndCatProgress, PBM_SETRANGE32, 0, 100);
    SendMessageW(g_app.hwndCatProgress, PBM_SETPOS, 0, 0);
    SetWindowTextW(g_app.hwndCatProgressLabel, (displayName + L" をダウンロード中...").c_str());
    SetStatus(displayName + L" をダウンロードしています...");

    HWND hwnd = g_app.hwndMain;
    g_app.downloadThread = std::thread([hwnd, url, destPath, fileName, displayName, expectedSha256]() {
        auto* res = new AsyncDownloadResult();
        res->modName = displayName;
        res->fileName = fileName;

        auto lastPost = GetTickCount64();
        res->ok = edudll::DownloadFileWithProgress(
            url,
            destPath,
            true,
            expectedSha256,
            [&](const edudll::DownloadProgress& prog) {
                ULONGLONG now = GetTickCount64();
                if (now - lastPost >= 80 || (prog.totalBytes > 0 && prog.bytesDownloaded >= prog.totalBytes)) {
                    lastPost = now;
                    auto* p = new edudll::DownloadProgress(prog);
                    PostMessageW(hwnd, WM_APP_DOWNLOAD_PROGRESS, 0, reinterpret_cast<LPARAM>(p));
                }
            },
            &g_app.cancelDownload,
            res->errMsg);

        res->canceled = g_app.cancelDownload.load();
        PostMessageW(hwnd, WM_APP_DOWNLOAD_DONE, 0, reinterpret_cast<LPARAM>(res));
    });
}

// ============================================================================
// Actions (Toggle / Install / Delete / Save / Reset)
// ============================================================================

bool ToggleModEnabled(size_t modIdx, bool newEnabled) {
    if (modIdx >= g_app.allMods.size()) return false;
    ModEntry& m = g_app.allMods[modIdx];
    if (m.enabled == newEnabled) return true;

    std::wstring targetPath = newEnabled
        ? (g_app.modsDir + L"\\" + m.baseDllName)
        : (g_app.modsDir + L"\\" + m.baseDllName + kDisabledSuffix);

    if (!MoveFileExW(m.filePath.c_str(), targetPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DWORD err = GetLastError();
        MessageBoxW(g_app.hwndMain,
            (L"Mod の状態変更に失敗しました。\nMinecraft Education が起動中の場合は一度終了してからお試しください。\n\nエラーコード: " +
             std::to_wstring(err)).c_str(),
            L"EducationDLL - エラー", MB_OK | MB_ICONERROR);
        return false;
    }

    m.filePath = targetPath;
    m.enabled = newEnabled;
    m.fileName = newEnabled ? m.baseDllName : (m.baseDllName + kDisabledSuffix);
    SetStatus(m.name + (newEnabled ? L" を有効にしました。" : L" を無効にしました。"));
    return true;
}

void InstallDllFiles(const std::vector<std::wstring>& sourcePaths) {
    int added = 0;
    std::wstring lastBaseName;

    for (const auto& src : sourcePaths) {
        if (!FileExists(src)) continue;
        size_t pos = src.find_last_of(L"\\/");
        std::wstring fileName = (pos != std::wstring::npos) ? src.substr(pos + 1) : src;
        if (!EndsWithNoCase(fileName, L".dll")) {
            MessageBoxW(g_app.hwndMain,
                (fileName + L" は .dll ファイルではないためスキップしました。").c_str(),
                L"EducationDLL - Mod の追加", MB_OK | MB_ICONWARNING);
            continue;
        }

        std::wstring dst = g_app.modsDir + L"\\" + fileName;
        if (ToLower(src) == ToLower(dst)) {
            continue;
        }

        if (FileExists(dst)) {
            int res = MessageBoxW(g_app.hwndMain,
                (fileName + L" はすでに mods フォルダに存在します。上書きしますか？").c_str(),
                L"EducationDLL - 上書き確認", MB_YESNO | MB_ICONQUESTION);
            if (res != IDYES) continue;
        }

        if (!CopyFileW(src.c_str(), dst.c_str(), FALSE)) {
            MessageBoxW(g_app.hwndMain,
                (fileName + L" のコピーに失敗しました (error=" + std::to_wstring(GetLastError()) + L")。\n"
                 L"Minecraft Education が起動中の場合は終了してからお試しください。").c_str(),
                L"EducationDLL - エラー", MB_OK | MB_ICONERROR);
            continue;
        }
        ++added;
        lastBaseName = fileName;
    }

    if (added > 0) {
        g_app.activeTab = ActiveTab::Installed;
        LayoutMainWindow();
        RefreshMods(lastBaseName);
        SetStatus(std::to_wstring(added) + L" 個の Mod を追加しました。");
    }
}

void HandleAddModButton() {
    std::vector<wchar_t> buf(32768, L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_app.hwndMain;
    ofn.lpstrFilter = L"Mod DLL ファイル (*.dll)\0*.dll\0すべてのファイル (*.*)\0*.*\0";
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = static_cast<DWORD>(buf.size());
    ofn.lpstrTitle = L"導入する Mod (.dll) を選択";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;

    if (!GetOpenFileNameW(&ofn)) return;

    std::vector<std::wstring> files;
    const wchar_t* p = buf.data();
    std::wstring first = p;
    p += first.size() + 1;
    if (*p == L'\0') {
        files.push_back(first);
    } else {
        while (*p != L'\0') {
            std::wstring name = p;
            files.push_back(first + L"\\" + name);
            p += name.size() + 1;
        }
    }
    InstallDllFiles(files);
}

void HandleDeleteSelectedMod() {
    if (g_app.selectedModIndex < 0 || g_app.selectedModIndex >= static_cast<int>(g_app.allMods.size())) return;
    const ModEntry& m = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];

    int res = MessageBoxW(g_app.hwndMain,
        (L"Mod「" + m.name + L"」(" + m.fileName + L") を削除しますか？\n"
         L"※ mods フォルダから DLL ファイルが削除されます。").c_str(),
        L"EducationDLL - Mod の削除", MB_YESNO | MB_ICONWARNING);
    if (res != IDYES) return;

    if (!DeleteFileW(m.filePath.c_str())) {
        MessageBoxW(g_app.hwndMain,
            (L"削除に失敗しました (error=" + std::to_wstring(GetLastError()) + L")。\n"
             L"Minecraft Education が起動中の場合は一度終了してからお試しください。").c_str(),
            L"EducationDLL - エラー", MB_OK | MB_ICONERROR);
        return;
    }

    std::wstring removedName = m.name;
    g_app.configDirty = false;
    RefreshMods();
    SetStatus(removedName + L" を削除しました。");
}

void HandleSaveCurrentConfig() {
    if (g_app.selectedModIndex < 0 || g_app.selectedModIndex >= static_cast<int>(g_app.allMods.size())) return;
    const ModEntry& mod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
    if (!mod.HasDeclarativeConfig() || !mod.hasSaveConfig) return;

    ValueStore store;
    for (const auto& b : g_app.dynamicBindings) {
        if (b.itemIndex >= g_app.currentConfigItems.size()) continue;
        const ConfigItem& item = g_app.currentConfigItems[b.itemIndex];
        switch (b.type) {
            case ConfigItemType::Bool: {
                bool checked = (SendMessageW(b.hwndMain, BM_GETCHECK, 0, 0) == BST_CHECKED);
                store.bools[item.key] = checked;
                break;
            }
            case ConfigItemType::Int: {
                std::wstring txt = WideTrim(GetControlText(b.hwndMain));
                int v = item.intVal;
                try {
                    if (!txt.empty()) v = std::stoi(txt);
                } catch (...) {}
                v = std::max(item.intMin, std::min(v, item.intMax));
                store.ints[item.key] = v;
                break;
            }
            case ConfigItemType::Float: {
                std::wstring txt = WideTrim(GetControlText(b.hwndMain));
                double v = item.floatVal;
                try {
                    if (!txt.empty()) v = std::stod(txt);
                } catch (...) {}
                v = std::max(item.floatMin, std::min(v, item.floatMax));
                store.floats[item.key] = v;
                break;
            }
            case ConfigItemType::String:
            case ConfigItemType::Multiline:
            case ConfigItemType::FilePath: {
                store.strings[item.key] = GetControlText(b.hwndMain);
                break;
            }
            case ConfigItemType::IntSlider: {
                int pos = static_cast<int>(SendMessageW(b.hwndMain, TBM_GETPOS, 0, 0));
                int v = item.intMin + pos * item.intStep;
                v = std::max(item.intMin, std::min(v, item.intMax));
                store.ints[item.key] = v;
                break;
            }
            case ConfigItemType::FloatSlider: {
                int pos = static_cast<int>(SendMessageW(b.hwndMain, TBM_GETPOS, 0, 0));
                double t = (b.sliderSteps > 0) ? (static_cast<double>(pos) / b.sliderSteps) : 0.0;
                double v = item.floatMin + t * (item.floatMax - item.floatMin);
                v = std::max(item.floatMin, std::min(v, item.floatMax));
                store.floats[item.key] = v;
                break;
            }
            case ConfigItemType::Color: {
                uint32_t col = b.colorVal;
                std::wstring txt = GetControlText(b.hwndMain);
                ParseColorHex(txt, item.colorIncludeAlpha, col);
                store.colors[item.key] = col;
                store.ints[item.key] = static_cast<int>(col);
                break;
            }
            case ConfigItemType::Keybind: {
                store.keybinds[item.key] = b.vkCode;
                store.ints[item.key] = b.vkCode;
                break;
            }
            case ConfigItemType::Choice: {
                int sel = static_cast<int>(SendMessageW(b.hwndMain, CB_GETCURSEL, 0, 0));
                if (sel == CB_ERR) sel = item.choiceIndex;
                store.choices[item.key] = sel;
                break;
            }
            default:
                break;
        }
    }

    std::wstring err;
    if (SaveModConfigValues(mod, store, err)) {
        g_app.configDirty = false;
        ModEntry& mutMod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
        if (mutMod.hasGetInfo) {
            QueryModInfo(mutMod, g_app.modsDir);
        }
        CrossReferenceManifest();
        UpdateRightPaneForSelection();
        SetCfgStatus(L"✓ 設定を保存しました。");
        SetStatus(mod.name + L" の設定を保存しました。");
    } else {
        SetCfgStatus(L"保存エラー");
        MessageBoxW(g_app.hwndMain, err.c_str(), L"EducationDLL - 保存エラー", MB_OK | MB_ICONERROR);
    }
}

void HandleResetCurrentConfig() {
    if (g_app.selectedModIndex < 0 || g_app.selectedModIndex >= static_cast<int>(g_app.allMods.size())) return;
    const ModEntry& mod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];

    int res = MessageBoxW(g_app.hwndMain,
        (mod.name + L" の設定を初期値に戻しますか？").c_str(),
        L"EducationDLL - 初期化確認", MB_YESNO | MB_ICONQUESTION);
    if (res != IDYES) return;

    std::wstring err;
    if (InvokeModReset(mod, err)) {
        g_app.configDirty = false;
        ModEntry& mutMod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
        if (mutMod.hasGetInfo || mutMod.hasRegisterConfig) {
            QueryModInfo(mutMod, g_app.modsDir);
        }
        UpdateRightPaneForSelection();
        SetCfgStatus(L"初期値に戻しました。");
        SetStatus(mod.name + L" の設定を初期値に戻しました。");
    } else {
        MessageBoxW(g_app.hwndMain,
            err.empty() ? L"初期値へのリセットに失敗しました。" : err.c_str(),
            L"EducationDLL - エラー", MB_OK | MB_ICONERROR);
    }
}

void HandleDynamicButtonClick(int ctrlId) {
    if (g_app.selectedModIndex < 0 || g_app.selectedModIndex >= static_cast<int>(g_app.allMods.size())) return;
    const ModEntry& mod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];

    for (size_t bi = 0; bi < g_app.dynamicBindings.size(); ++bi) {
        auto& b = g_app.dynamicBindings[bi];
        if (b.auxCtrlId != ctrlId && b.extraCtrlId != ctrlId) continue;
        if (b.itemIndex >= g_app.currentConfigItems.size()) return;
        const ConfigItem& item = g_app.currentConfigItems[b.itemIndex];

        if (b.type == ConfigItemType::Color && (b.auxCtrlId == ctrlId || b.extraCtrlId == ctrlId)) {
            static COLORREF customColors[16]{};
            CHOOSECOLORW cc{};
            cc.lStructSize = sizeof(cc);
            cc.hwndOwner = g_app.hwndMain;
            cc.lpCustColors = customColors;
            uint32_t r = (b.colorVal >> 16) & 0xFF;
            uint32_t g = (b.colorVal >> 8) & 0xFF;
            uint32_t bl = b.colorVal & 0xFF;
            cc.rgbResult = RGB(r, g, bl);
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            if (ChooseColorW(&cc)) {
                uint32_t newRgb = (static_cast<uint32_t>(GetRValue(cc.rgbResult)) << 16) |
                                  (static_cast<uint32_t>(GetGValue(cc.rgbResult)) << 8) |
                                  static_cast<uint32_t>(GetBValue(cc.rgbResult));
                if (item.colorIncludeAlpha) {
                    b.colorVal = (b.colorVal & 0xFF000000u) | newRgb;
                } else {
                    b.colorVal = newRgb;
                }
                SetWindowTextW(b.hwndMain, FormatColorHex(b.colorVal, item.colorIncludeAlpha).c_str());
                if (b.hwndExtra) InvalidateRect(b.hwndExtra, nullptr, TRUE);
                MarkConfigDirty(true);
            }
            return;
        }

        if (b.type == ConfigItemType::Keybind) {
            if (b.extraCtrlId == ctrlId) {
                g_listeningKeybindIndex = -1;
                b.vkCode = 0;
                SetWindowTextW(b.hwndMain, FormatVkKeyName(0).c_str());
                MarkConfigDirty(true);
                return;
            }
            if (b.auxCtrlId == ctrlId) {
                if (g_listeningKeybindIndex == static_cast<int>(bi)) {
                    g_listeningKeybindIndex = -1;
                    SetWindowTextW(b.hwndMain, FormatVkKeyName(b.vkCode).c_str());
                } else {
                    if (g_listeningKeybindIndex >= 0 &&
                        g_listeningKeybindIndex < static_cast<int>(g_app.dynamicBindings.size())) {
                        auto& prev = g_app.dynamicBindings[static_cast<size_t>(g_listeningKeybindIndex)];
                        SetWindowTextW(prev.hwndMain, FormatVkKeyName(prev.vkCode).c_str());
                    }
                    g_listeningKeybindIndex = static_cast<int>(bi);
                    SetWindowTextW(b.hwndMain, L"キーを押してください... (Esc: 取消)");
                }
                return;
            }
        }

        if (b.type == ConfigItemType::FilePath) {
            if (item.isFolder) {
                std::wstring chosen;
                if (BrowseForFolder(g_app.hwndMain, g_app.modsDir, chosen)) {
                    SetWindowTextW(b.hwndMain, chosen.c_str());
                    MarkConfigDirty(true);
                }
            } else {
                wchar_t fileBuf[MAX_PATH * 4]{};
                std::vector<wchar_t> filterBuf = BuildWin32Filter(item.fileFilter);
                OPENFILENAMEW ofn{};
                ofn.lStructSize = sizeof(ofn);
                ofn.hwndOwner = g_app.hwndMain;
                ofn.lpstrFilter = filterBuf.data();
                ofn.lpstrFile = fileBuf;
                ofn.nMaxFile = static_cast<DWORD>(_countof(fileBuf));
                ofn.lpstrInitialDir = g_app.modsDir.c_str();
                ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
                if (GetOpenFileNameW(&ofn)) {
                    std::wstring selected = fileBuf;
                    std::wstring prefix = ToLower(g_app.modsDir + L"\\");
                    if (ToLower(selected).rfind(prefix, 0) == 0) {
                        selected = selected.substr(prefix.size());
                    }
                    SetWindowTextW(b.hwndMain, selected.c_str());
                    MarkConfigDirty(true);
                }
            }
            return;
        }

        if (b.type == ConfigItemType::Button) {
            std::wstring msg;
            bool ok = InvokeModAction(mod, item.key, g_app.hwndMain, msg);
            if (!msg.empty()) {
                MessageBoxW(g_app.hwndMain, msg.c_str(),
                    mod.name.c_str(), MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));
            }
            ModEntry& mutMod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
            if (mutMod.hasGetInfo || mutMod.hasRegisterConfig) {
                QueryModInfo(mutMod, g_app.modsDir);
            }
            UpdateRightPaneForSelection();
            return;
        }
    }
}

void RevealModInExplorer(const ModEntry& m) {
    std::wstring arg = L"/select,\"" + m.filePath + L"\"";
    ShellExecuteW(g_app.hwndMain, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
}

// ============================================================================
// Launcher & Manifest Settings Dialog (config.ini)
// ============================================================================

struct LauncherDlgState {
    HWND hwndAumidEdit = nullptr;
    HWND hwndManifestEdit = nullptr;
    bool done = false;
    bool manifestUrlChanged = false;
};

LRESULT CALLBACK LauncherDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<LauncherDlgState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            st = reinterpret_cast<LauncherDlgState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            int pad = g_app.S(18);
            int w = g_app.S(540);
            int y = pad;

            auto mkLabel = [&](const wchar_t* text, int h, HFONT f) {
                HWND hw = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT,
                    pad, y, w - pad * 2, h, hwnd, nullptr, g_app.hInst, nullptr);
                SendMessageW(hw, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
                y += h;
                return hw;
            };

            mkLabel(L"UWP 版 Minecraft Education の AppUserModelId (AUMID):", g_app.S(22), g_app.hFontBold);
            std::wstring curAumid = ReadIniString(g_app.iniPath, L"UWP", L"AppUserModelId", kDefaultUwpAumid);
            st->hwndAumidEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", curAumid.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                pad, y + g_app.S(2), w - pad * 2, g_app.S(27),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_AUMID_EDIT), g_app.hInst, nullptr);
            SendMessageW(st->hwndAumidEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            y += g_app.S(36);

            HWND hDef = CreateWindowExW(0, L"BUTTON", L"AUMID をデフォルトに戻す",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                pad, y, g_app.S(170), g_app.S(26),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_AUMID_DEFAULT), g_app.hInst, nullptr);
            SendMessageW(hDef, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            y += g_app.S(42);

            mkLabel(L"リモート Mod マニフェスト URL (空欄時は既定の GitHub マニフェストを自動取得):", g_app.S(22), g_app.hFontBold);
            std::wstring curManifest = ReadIniString(g_app.iniPath, L"Manifest", L"Url", L"");
            st->hwndManifestEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", curManifest.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                pad, y + g_app.S(2), w - pad * 2, g_app.S(27),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_MANIFEST_EDIT), g_app.hInst, nullptr);
            SendMessageW(st->hwndManifestEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            SendMessageW(st->hwndManifestEdit, EM_SETCUEBANNER, TRUE,
                reinterpret_cast<LPARAM>(L"例: https://raw.githubusercontent.com/.../mods_manifest.json"));
            y += g_app.S(36);

            HWND hClear = CreateWindowExW(0, L"BUTTON", L"デフォルトに戻す",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                pad, y, g_app.S(126), g_app.S(26),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_MANIFEST_CLEAR), g_app.hInst, nullptr);
            SendMessageW(hClear, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);

            HWND hOpenMan = CreateWindowExW(0, L"BUTTON", L"mods_manifest.json を開く",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                pad + g_app.S(134), y, g_app.S(186), g_app.S(26),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_MANIFEST_OPEN), g_app.hInst, nullptr);
            SendMessageW(hOpenMan, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            y += g_app.S(46);

            HWND hOk = CreateWindowExW(0, L"BUTTON", L"保存",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                w - pad - g_app.S(184), y, g_app.S(88), g_app.S(29),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_OK), g_app.hInst, nullptr);
            SendMessageW(hOk, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);

            HWND hCancel = CreateWindowExW(0, L"BUTTON", L"キャンセル",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                w - pad - g_app.S(88), y, g_app.S(88), g_app.S(29),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_CANCEL), g_app.hInst, nullptr);
            SendMessageW(hCancel, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);

            ApplyDarkTitleBarAndScrollbars(hwnd, g_theme.isDark);
            ApplyControlTheme(st->hwndAumidEdit, L"DarkMode_Explorer", L"Explorer");
            ApplyControlTheme(st->hwndManifestEdit, L"DarkMode_Explorer", L"Explorer");
            ApplyControlTheme(hDef, L"DarkMode_Explorer", L"Explorer");
            ApplyControlTheme(hClear, L"DarkMode_Explorer", L"Explorer");
            ApplyControlTheme(hOpenMan, L"DarkMode_Explorer", L"Explorer");
            ApplyControlTheme(hOk, L"DarkMode_Explorer", L"Explorer");
            ApplyControlTheme(hCancel, L"DarkMode_Explorer", L"Explorer");
            return 0;
        }
        case WM_ERASEBKGND: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, g_app.hBrBg);
            return 1;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, g_theme.textPrimary);
            return reinterpret_cast<LRESULT>(g_app.hBrBg);
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, g_theme.textPrimary);
            SetBkColor(hdc, g_theme.controlBg);
            return reinterpret_cast<LRESULT>(g_app.hBrControl);
        }
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, g_theme.textPrimary);
            return reinterpret_cast<LRESULT>(g_app.hBrBg);
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == IDC_DLG_AUMID_DEFAULT && st) {
                SetWindowTextW(st->hwndAumidEdit, kDefaultUwpAumid);
                return 0;
            }
            if (id == IDC_DLG_MANIFEST_CLEAR && st) {
                SetWindowTextW(st->hwndManifestEdit, L"");
                return 0;
            }
            if (id == IDC_DLG_MANIFEST_OPEN) {
                if (FileExists(g_app.localManifestPath)) {
                    ShellExecuteW(hwnd, L"open", g_app.localManifestPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                } else {
                    MessageBoxW(hwnd, (L"ファイルが見つかりません:\n" + g_app.localManifestPath).c_str(),
                        L"EducationDLL", MB_OK | MB_ICONWARNING);
                }
                return 0;
            }
            if (id == IDC_DLG_OK && st) {
                std::wstring oldUrl = WideTrim(ReadIniString(g_app.iniPath, L"Manifest", L"Url", L""));
                std::wstring aumid = WideTrim(GetControlText(st->hwndAumidEdit));
                if (aumid.empty()) aumid = kDefaultUwpAumid;
                std::wstring manUrl = WideTrim(GetControlText(st->hwndManifestEdit));

                WritePrivateProfileStringW(L"UWP", L"AppUserModelId", aumid.c_str(), g_app.iniPath.c_str());
                WritePrivateProfileStringW(L"Manifest", L"Url", manUrl.c_str(), g_app.iniPath.c_str());
                st->manifestUrlChanged = (oldUrl != manUrl);
                SetStatus(L"ランチャー・マニフェスト設定 (config.ini) を保存しました。");
                st->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDC_DLG_CANCEL && st) {
                st->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            if (st) st->done = true;
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void OpenLauncherSettingsDialog() {
    LauncherDlgState st;
    int w = g_app.S(556);
    int h = g_app.S(292);
    RECT rcParent{};
    GetWindowRect(g_app.hwndMain, &rcParent);
    int x = rcParent.left + ((rcParent.right - rcParent.left) - w) / 2;
    int y = rcParent.top + ((rcParent.bottom - rcParent.top) - h) / 2;

    EnableWindow(g_app.hwndMain, FALSE);
    HWND hDlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        kLauncherDlgClass,
        L"EducationDLL - ランチャー & マニフェスト設定",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        x, y, w, h,
        g_app.hwndMain, nullptr, g_app.hInst, &st);

    MSG msg{};
    bool gotQuit = false;
    WPARAM quitCode = 0;
    while (!st.done && IsWindow(hDlg)) {
        BOOL gm = GetMessageW(&msg, nullptr, 0, 0);
        if (gm == 0) {
            gotQuit = true;
            quitCode = msg.wParam;
            break;
        }
        if (gm < 0) break;
        if (!IsDialogMessageW(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (IsWindow(g_app.hwndMain)) {
        EnableWindow(g_app.hwndMain, TRUE);
        SetForegroundWindow(g_app.hwndMain);
    }
    if (gotQuit) {
        PostQuitMessage(static_cast<int>(quitCode));
        return;
    }
    if (st.manifestUrlChanged) {
        RefreshManifestAsync(true);
    }
}

// ============================================================================
// Direct URL Download Modal Dialog
// ============================================================================

struct DirectUrlDlgState {
    HWND hwndUrl = nullptr;
    HWND hwndFileName = nullptr;
    bool done = false;
    bool accepted = false;
    std::wstring url;
    std::wstring fileName;
};

LRESULT CALLBACK DirectUrlDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<DirectUrlDlgState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            st = reinterpret_cast<DirectUrlDlgState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            int pad = g_app.S(18);
            int w = g_app.S(520);
            int y = pad;

            HWND hL1 = CreateWindowExW(0, L"STATIC", L"ダウンロードする DLL の URL (http / https):",
                WS_CHILD | WS_VISIBLE | SS_LEFT, pad, y, w - pad * 2, g_app.S(22), hwnd, nullptr, g_app.hInst, nullptr);
            SendMessageW(hL1, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontBold), TRUE);
            y += g_app.S(24);

            st->hwndUrl = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                pad, y, w - pad * 2, g_app.S(27), hwnd, reinterpret_cast<HMENU>(IDC_URL_EDIT), g_app.hInst, nullptr);
            SendMessageW(st->hwndUrl, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            SendMessageW(st->hwndUrl, EM_SETCUEBANNER, TRUE,
                reinterpret_cast<LPARAM>(L"https://example.com/MyMod.dll"));
            y += g_app.S(38);

            HWND hL2 = CreateWindowExW(0, L"STATIC", L"保存するファイル名 (mods\\ 配下・.dll 必須):",
                WS_CHILD | WS_VISIBLE | SS_LEFT, pad, y, w - pad * 2, g_app.S(22), hwnd, nullptr, g_app.hInst, nullptr);
            SendMessageW(hL2, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontBold), TRUE);
            y += g_app.S(24);

            st->hwndFileName = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                pad, y, w - pad * 2, g_app.S(27), hwnd, reinterpret_cast<HMENU>(IDC_URL_FILENAME_EDIT), g_app.hInst, nullptr);
            SendMessageW(st->hwndFileName, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            SendMessageW(st->hwndFileName, EM_SETCUEBANNER, TRUE,
                reinterpret_cast<LPARAM>(L"URL から自動入力されます"));
            y += g_app.S(44);

            HWND hOk = CreateWindowExW(0, L"BUTTON", L"ダウンロード",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                w - pad - g_app.S(200), y, g_app.S(104), g_app.S(29),
                hwnd, reinterpret_cast<HMENU>(IDC_URL_OK), g_app.hInst, nullptr);
            SendMessageW(hOk, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);

            HWND hCancel = CreateWindowExW(0, L"BUTTON", L"キャンセル",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                w - pad - g_app.S(88), y, g_app.S(88), g_app.S(29),
                hwnd, reinterpret_cast<HMENU>(IDC_URL_CANCEL), g_app.hInst, nullptr);
            SendMessageW(hCancel, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);

            ApplyDarkTitleBarAndScrollbars(hwnd, g_theme.isDark);
            ApplyControlTheme(st->hwndUrl, L"DarkMode_Explorer", L"Explorer");
            ApplyControlTheme(st->hwndFileName, L"DarkMode_Explorer", L"Explorer");
            ApplyControlTheme(hOk, L"DarkMode_Explorer", L"Explorer");
            ApplyControlTheme(hCancel, L"DarkMode_Explorer", L"Explorer");
            return 0;
        }
        case WM_ERASEBKGND: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, g_app.hBrBg);
            return 1;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, g_theme.textPrimary);
            return reinterpret_cast<LRESULT>(g_app.hBrBg);
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, g_theme.textPrimary);
            SetBkColor(hdc, g_theme.controlBg);
            return reinterpret_cast<LRESULT>(g_app.hBrControl);
        }
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, g_theme.textPrimary);
            return reinterpret_cast<LRESULT>(g_app.hBrBg);
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (id == IDC_URL_EDIT && code == EN_CHANGE && st) {
                std::wstring u = WideTrim(GetControlText(st->hwndUrl));
                std::wstring guessed = edudll::ExtractFileNameFromUrl(u);
                if (edudll::IsSafeDllFileName(guessed)) {
                    SetWindowTextW(st->hwndFileName, guessed.c_str());
                }
                return 0;
            }
            if (id == IDC_URL_OK && st) {
                std::wstring u = WideTrim(GetControlText(st->hwndUrl));
                std::wstring fn = WideTrim(GetControlText(st->hwndFileName));
                if (fn.empty()) fn = edudll::ExtractFileNameFromUrl(u);
                if (u.empty()) {
                    MessageBoxW(hwnd, L"URL を入力してください。", L"EducationDLL", MB_OK | MB_ICONWARNING);
                    return 0;
                }
                if (!edudll::IsSafeDllFileName(fn)) {
                    MessageBoxW(hwnd, L"保存ファイル名は .dll で終わる安全なファイル名にしてください。",
                        L"EducationDLL", MB_OK | MB_ICONWARNING);
                    return 0;
                }
                st->url = u;
                st->fileName = fn;
                st->accepted = true;
                st->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDC_URL_CANCEL && st) {
                st->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            if (st) st->done = true;
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void OpenDirectUrlDownloadDialog() {
    DirectUrlDlgState st;
    int w = g_app.S(536);
    int h = g_app.S(216);
    RECT rcParent{};
    GetWindowRect(g_app.hwndMain, &rcParent);
    int x = rcParent.left + ((rcParent.right - rcParent.left) - w) / 2;
    int y = rcParent.top + ((rcParent.bottom - rcParent.top) - h) / 2;

    EnableWindow(g_app.hwndMain, FALSE);
    HWND hDlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        kDirectUrlDlgClass,
        L"EducationDLL - URL から直接 DLL をダウンロード",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        x, y, w, h,
        g_app.hwndMain, nullptr, g_app.hInst, &st);

    MSG msg{};
    bool gotQuit = false;
    WPARAM quitCode = 0;
    while (!st.done && IsWindow(hDlg)) {
        BOOL gm = GetMessageW(&msg, nullptr, 0, 0);
        if (gm == 0) {
            gotQuit = true;
            quitCode = msg.wParam;
            break;
        }
        if (gm < 0) break;
        if (!IsDialogMessageW(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (IsWindow(g_app.hwndMain)) {
        EnableWindow(g_app.hwndMain, TRUE);
        SetForegroundWindow(g_app.hwndMain);
    }
    if (gotQuit) {
        PostQuitMessage(static_cast<int>(quitCode));
        return;
    }
    if (st.accepted) {
        StartDownload(st.url, st.fileName, st.fileName, L"");
    }
}

// ============================================================================
// Scroll Panel Window Procedure
// ============================================================================

LRESULT CALLBACK ScrollPanelProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_VSCROLL: {
            SCROLLINFO si{};
            si.cbSize = sizeof(si);
            si.fMask = SIF_ALL;
            GetScrollInfo(hwnd, SB_VERT, &si);
            int pos = si.nPos;
            switch (LOWORD(wParam)) {
                case SB_LINEUP: pos -= g_app.S(24); break;
                case SB_LINEDOWN: pos += g_app.S(24); break;
                case SB_PAGEUP: pos -= static_cast<int>(si.nPage); break;
                case SB_PAGEDOWN: pos += static_cast<int>(si.nPage); break;
                case SB_THUMBTRACK: pos = si.nTrackPos; break;
                default: break;
            }
            ScrollPanelTo(pos);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            ScrollPanelTo(g_app.scrollY - (delta / WHEEL_DELTA) * g_app.S(48));
            return 0;
        }
        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (dis && dis->CtlType == ODT_BUTTON) {
                for (const auto& b : g_app.dynamicBindings) {
                    if (b.type == ConfigItemType::Color && b.extraCtrlId == static_cast<int>(dis->CtlID)) {
                        Gdiplus::Graphics g(dis->hDC);
                        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
                        RECT r = dis->rcItem;
                        Gdiplus::GraphicsPath p;
                        AddRoundRect(p, static_cast<Gdiplus::REAL>(r.left) + 0.5f, static_cast<Gdiplus::REAL>(r.top) + 0.5f,
                            static_cast<Gdiplus::REAL>(r.right - r.left) - 1.0f,
                            static_cast<Gdiplus::REAL>(r.bottom - r.top) - 1.0f, static_cast<Gdiplus::REAL>(g_app.S(5)));
                        Gdiplus::SolidBrush br(Gdiplus::Color(255,
                            static_cast<BYTE>((b.colorVal >> 16) & 0xFF),
                            static_cast<BYTE>((b.colorVal >> 8) & 0xFF),
                            static_cast<BYTE>(b.colorVal & 0xFF)));
                        Gdiplus::Pen border(Gdiplus::Color(255, 148, 163, 184), 1.0f);
                        g.FillPath(&br, &p);
                        g.DrawPath(&border, &p);
                        return TRUE;
                    }
                }
            }
            break;
        }
        case WM_HSCROLL: {
            HWND hTrack = reinterpret_cast<HWND>(lParam);
            for (const auto& b : g_app.dynamicBindings) {
                if (b.hwndMain != hTrack) continue;
                if (b.itemIndex >= g_app.currentConfigItems.size()) break;
                const ConfigItem& item = g_app.currentConfigItems[b.itemIndex];
                if (b.type == ConfigItemType::IntSlider) {
                    int pos = static_cast<int>(SendMessageW(hTrack, TBM_GETPOS, 0, 0));
                    int val = std::max(item.intMin, std::min(item.intMin + pos * item.intStep, item.intMax));
                    if (b.hwndAux) SetWindowTextW(b.hwndAux, std::to_wstring(val).c_str());
                    MarkConfigDirty(true);
                } else if (b.type == ConfigItemType::FloatSlider) {
                    int pos = static_cast<int>(SendMessageW(hTrack, TBM_GETPOS, 0, 0));
                    double t = (b.sliderSteps > 0) ? (static_cast<double>(pos) / b.sliderSteps) : 0.0;
                    double val = std::max(item.floatMin, std::min(item.floatMin + t * (item.floatMax - item.floatMin), item.floatMax));
                    wchar_t buf[64]{};
                    std::swprintf(buf, _countof(buf), L"%.2f", val);
                    if (b.hwndAux) SetWindowTextW(b.hwndAux, buf);
                    MarkConfigDirty(true);
                }
                return 0;
            }
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (code == BN_CLICKED && id >= IDC_DYNAMIC_BTN_BASE) {
                HandleDynamicButtonClick(id);
                return 0;
            }
            if (id >= IDC_DYNAMIC_BASE && id < IDC_DYNAMIC_BTN_BASE) {
                if (code == EN_CHANGE) {
                    for (auto& b : g_app.dynamicBindings) {
                        if (b.mainCtrlId == id && b.type == ConfigItemType::Color &&
                            b.itemIndex < g_app.currentConfigItems.size()) {
                            uint32_t parsed = 0;
                            if (ParseColorHex(GetControlText(b.hwndMain),
                                g_app.currentConfigItems[b.itemIndex].colorIncludeAlpha, parsed)) {
                                b.colorVal = parsed;
                                if (b.hwndExtra) InvalidateRect(b.hwndExtra, nullptr, TRUE);
                            }
                            break;
                        }
                    }
                }
                if (code == BN_CLICKED || code == EN_CHANGE || code == CBN_SELCHANGE) {
                    MarkConfigDirty(true);
                }
            }
            break;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, g_theme.textPrimary);
            SetBkColor(hdc, g_theme.controlBg);
            return reinterpret_cast<LRESULT>(g_app.hBrControl);
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND hCtrl = reinterpret_cast<HWND>(lParam);
            LONG_PTR tag = GetWindowLongPtrW(hCtrl, GWLP_USERDATA);
            if (tag >= 100 && tag <= 102) {
                int st = static_cast<int>(tag - 100);
                SetBkMode(hdc, TRANSPARENT);
                if (st == EDUMOD_INFO_WARNING) {
                    SetTextColor(hdc, g_theme.infoWarnFg);
                    return reinterpret_cast<LRESULT>(g_app.hBrInfoWarn);
                } else if (st == EDUMOD_INFO_TIP) {
                    SetTextColor(hdc, g_theme.infoTipFg);
                    return reinterpret_cast<LRESULT>(g_app.hBrInfoTip);
                } else {
                    SetTextColor(hdc, g_theme.infoNoteFg);
                    return reinterpret_cast<LRESULT>(g_app.hBrInfoNote);
                }
            }
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, g_theme.textBody);
            return reinterpret_cast<LRESULT>(g_app.hBrCard);
        }
        case WM_ERASEBKGND: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, g_app.hBrCard);
            return 1;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// Owner-Draw Modern Buttons
// ============================================================================

void DrawModernButton(const DRAWITEMSTRUCT* dis) {
    if (!dis) return;
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    bool focused = (dis->itemState & ODS_FOCUS) != 0;
    int id = static_cast<int>(dis->CtlID);

    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    if (id == IDC_TAB_INSTALLED || id == IDC_TAB_CATALOG) {
        bool isActive = (id == IDC_TAB_INSTALLED && g_app.activeTab == ActiveTab::Installed) ||
                        (id == IDC_TAB_CATALOG && g_app.activeTab == ActiveTab::Catalog);

        Gdiplus::SolidBrush bg(Gdiplus::Color(255, GetRValue(g_theme.toolbar), GetGValue(g_theme.toolbar), GetBValue(g_theme.toolbar)));
        g.FillRectangle(&bg, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);

        std::wstring label;
        if (id == IDC_TAB_INSTALLED) {
            int enabledCount = 0;
            for (const auto& m : g_app.allMods) if (m.enabled) ++enabledCount;
            label = L"インストール済み  (" + std::to_wstring(enabledCount) + L"/" + std::to_wstring(g_app.allMods.size()) + L")";
        } else {
            label = L"Mod を探す / ダウンロード  (" + std::to_wstring(g_app.manifest.mods.size()) + L")";
        }

        Gdiplus::FontFamily ff(L"Yu Gothic UI");
        Gdiplus::Font font(&ff, static_cast<Gdiplus::REAL>(g_app.S(13)),
            isActive ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        COLORREF tc = isActive ? g_theme.primary : g_theme.textMuted;
        Gdiplus::SolidBrush fg(Gdiplus::Color(255, GetRValue(tc), GetGValue(tc), GetBValue(tc)));
        Gdiplus::StringFormat sf;
        sf.SetAlignment(Gdiplus::StringAlignmentCenter);
        sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::RectF rf(static_cast<Gdiplus::REAL>(rc.left), static_cast<Gdiplus::REAL>(rc.top),
            static_cast<Gdiplus::REAL>(rc.right - rc.left), static_cast<Gdiplus::REAL>(rc.bottom - rc.top));
        g.DrawString(label.c_str(), -1, &font, rf, &sf, &fg);

        if (isActive) {
            Gdiplus::SolidBrush bar(Gdiplus::Color(255, GetRValue(g_theme.primary), GetGValue(g_theme.primary), GetBValue(g_theme.primary)));
            g.FillRectangle(&bar, rc.left + g_app.S(12), rc.bottom - g_app.S(3),
                (rc.right - rc.left) - g_app.S(24), g_app.S(3));
        }
        return;
    }

    // Determine parent background so rounded corners blend cleanly
    bool isToolbarBtn = (id == IDC_BTN_ADD_MOD || id == IDC_BTN_OPEN_MODS || id == IDC_BTN_REFRESH ||
                         id == IDC_BTN_CHECK_UPDATE || id == IDC_BTN_THEME || id == IDC_BTN_LAUNCHER_CFG ||
                         id == IDC_BTN_LAUNCH_MC);
    bool isCatTopBtn = (id == IDC_CAT_REFRESH || id == IDC_CAT_DIRECT_URL || id == IDC_CAT_OPEN_MANIFEST);
    COLORREF bgParent = isToolbarBtn ? g_theme.toolbar : (isCatTopBtn ? g_theme.bg : g_theme.surface);
    HBRUSH hParentBr = CreateSolidBrush(bgParent);
    FillRect(hdc, &rc, hParentBr);
    DeleteObject(hParentBr);

    bool isSolidAccent = (id == IDC_BTN_LAUNCH_MC || id == IDC_BTN_SAVE_CFG || id == IDC_CAT_BTN_DOWNLOAD);
    bool isDangerBtn = (id == IDC_BTN_DELETE_MOD);
    bool isUpdateBtn = (id == IDC_BTN_UPDATE_INSTALLED);

    COLORREF fill = g_theme.controlBg;
    COLORREF borderCol = g_theme.border;
    COLORREF fgCol = g_theme.textPrimary;
    bool boldText = isSolidAccent || isUpdateBtn;

    if (disabled) {
        fill = g_theme.disabledBtn;
        borderCol = g_theme.borderSoft;
        fgCol = g_theme.textMuted;
    } else if (id == IDC_BTN_LAUNCH_MC) {
        fill = pressed ? g_theme.launchHov : g_theme.launch;
        borderCol = fill;
        fgCol = RGB(255, 255, 255);
    } else if (id == IDC_BTN_SAVE_CFG) {
        fill = pressed ? g_theme.primaryHov : (g_app.configDirty ? g_theme.amber : g_theme.primary);
        borderCol = fill;
        fgCol = RGB(255, 255, 255);
    } else if (id == IDC_CAT_BTN_DOWNLOAD) {
        fill = pressed ? g_theme.primaryHov : g_theme.primary;
        borderCol = fill;
        fgCol = RGB(255, 255, 255);
    } else if (isDangerBtn) {
        fill = pressed ? g_theme.danger : g_theme.dangerBg;
        borderCol = g_theme.danger;
        fgCol = pressed ? RGB(255, 255, 255) : g_theme.danger;
    } else if (isUpdateBtn) {
        fill = pressed ? g_theme.amber : g_theme.amberBg;
        borderCol = g_theme.amber;
        fgCol = pressed ? RGB(255, 255, 255) : g_theme.amber;
    } else {
        fill = pressed ? g_theme.controlPress : g_theme.controlBg;
        borderCol = focused ? g_theme.primary : g_theme.border;
        fgCol = g_theme.textPrimary;
    }

    Gdiplus::GraphicsPath path;
    AddRoundRect(path,
        static_cast<Gdiplus::REAL>(rc.left) + 0.5f,
        static_cast<Gdiplus::REAL>(rc.top) + 0.5f,
        static_cast<Gdiplus::REAL>(rc.right - rc.left) - 1.0f,
        static_cast<Gdiplus::REAL>(rc.bottom - rc.top) - 1.0f,
        static_cast<Gdiplus::REAL>(g_app.S(6)));
    Gdiplus::SolidBrush br(Gdiplus::Color(255, GetRValue(fill), GetGValue(fill), GetBValue(fill)));
    g.FillPath(&br, &path);

    if (!isSolidAccent || disabled) {
        Gdiplus::Pen pen(Gdiplus::Color(255, GetRValue(borderCol), GetGValue(borderCol), GetBValue(borderCol)), 1.0f);
        g.DrawPath(&pen, &path);
    }

    std::wstring txt = GetControlText(dis->hwndItem);
    Gdiplus::FontFamily ff(L"Yu Gothic UI");
    Gdiplus::Font font(&ff, static_cast<Gdiplus::REAL>(g_app.S(12)),
        boldText ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush fg(Gdiplus::Color(255, GetRValue(fgCol), GetGValue(fgCol), GetBValue(fgCol)));
    Gdiplus::StringFormat sf;
    sf.SetAlignment(Gdiplus::StringAlignmentCenter);
    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    Gdiplus::RectF rf(static_cast<Gdiplus::REAL>(rc.left), static_cast<Gdiplus::REAL>(rc.top),
        static_cast<Gdiplus::REAL>(rc.right - rc.left), static_cast<Gdiplus::REAL>(rc.bottom - rc.top));
    g.DrawString(txt.c_str(), -1, &font, rf, &sf, &fg);
}

// ============================================================================
// Main Window Layout & Visibility
// ============================================================================

void LayoutMainWindow() {
    if (!g_app.hwndMain) return;
    RECT rc{};
    GetClientRect(g_app.hwndMain, &rc);
    int W = rc.right - rc.left;
    int H = rc.bottom - rc.top;

    int pad = g_app.S(12);
    int toolbarH = g_app.S(54);
    int tabBarH = g_app.S(38);
    int statusH = g_app.S(26);

    g_app.rcToolbar = { 0, 0, W, toolbarH };
    g_app.rcTabBar = { 0, toolbarH, W, toolbarH + tabBarH };

    // Top toolbar buttons (right-to-left)
    int btnH = g_app.S(32);
    int btnY = (toolbarH - btnH) / 2;
    int rx = W - pad;
    auto placeRightBtn = [&](HWND h, int w) {
        rx -= w;
        MoveWindow(h, rx, btnY, w, btnH, TRUE);
        rx -= g_app.S(8);
    };

    placeRightBtn(g_app.hwndBtnLaunchMc, g_app.S(148));
    placeRightBtn(g_app.hwndBtnLauncherCfg, g_app.S(58));
    placeRightBtn(g_app.hwndBtnTheme, g_app.S(76));
    placeRightBtn(g_app.hwndBtnCheckUpdate, g_app.S(78));
    placeRightBtn(g_app.hwndBtnRefresh, g_app.S(82));
    placeRightBtn(g_app.hwndBtnOpenMods, g_app.S(94));
    placeRightBtn(g_app.hwndBtnAdd, g_app.S(88));

    // Tab bar
    MoveWindow(g_app.hwndTabInstalled, pad, toolbarH, g_app.S(210), tabBarH - 1, TRUE);
    MoveWindow(g_app.hwndTabCatalog, pad + g_app.S(216), toolbarH, g_app.S(246), tabBarH - 1, TRUE);
    int srcX = pad + g_app.S(476);
    int srcW = std::max(0, W - srcX - pad);
    MoveWindow(g_app.hwndManifestSrcLabel, srcX, toolbarH + g_app.S(11), srcW, g_app.S(18), TRUE);
    ShowWindow(g_app.hwndManifestSrcLabel, srcW >= g_app.S(160) ? SW_SHOW : SW_HIDE);

    // Body area
    int bodyTop = toolbarH + tabBarH + pad;
    int bodyH = std::max(g_app.S(220), H - bodyTop - statusH - pad);
    int leftW = std::min(g_app.S(350), std::max(g_app.S(250), W / 3 + g_app.S(16)));

    bool showInst = (g_app.activeTab == ActiveTab::Installed);
    bool showCat = (g_app.activeTab == ActiveTab::Catalog);

    auto vis = [](HWND h, bool show) {
        if (h) ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    };

    // Installed tab layout
    vis(g_app.hwndSearch, showInst);
    vis(g_app.hwndFilterCombo, showInst);
    vis(g_app.hwndLeftHeader, showInst);
    vis(g_app.hwndModList, showInst);
    vis(g_app.hwndScrollPanel, showInst);
    vis(g_app.hwndBtnSave, showInst);
    vis(g_app.hwndBtnReset, showInst);
    vis(g_app.hwndCfgStatus, showInst);

    int filterW = g_app.S(104);
    int searchW = std::max(g_app.S(100), leftW - filterW - g_app.S(6));
    MoveWindow(g_app.hwndSearch, pad, bodyTop, searchW, g_app.S(27), TRUE);
    MoveWindow(g_app.hwndFilterCombo, pad + searchW + g_app.S(6), bodyTop, filterW, g_app.S(200), TRUE);
    MoveWindow(g_app.hwndLeftHeader, pad, bodyTop + g_app.S(34), leftW, g_app.S(20), TRUE);
    MoveWindow(g_app.hwndModList, pad, bodyTop + g_app.S(56), leftW, bodyH - g_app.S(56), TRUE);

    {
        int c1 = g_app.S(56);
        int c2 = g_app.S(46);
        int c3 = g_app.S(48);
        int c0 = std::max(g_app.S(100), leftW - c1 - c2 - c3 - g_app.S(26));
        ListView_SetColumnWidth(g_app.hwndModList, 0, c0);
        ListView_SetColumnWidth(g_app.hwndModList, 1, c1);
        ListView_SetColumnWidth(g_app.hwndModList, 2, c2);
        ListView_SetColumnWidth(g_app.hwndModList, 3, c3);
    }

    int rightX = pad + leftW + pad;
    int rightW = std::max(g_app.S(300), W - rightX - pad);
    int headerH = g_app.S(148);
    int saveBarH = g_app.S(46);

    g_app.rcRightHeader = { rightX, bodyTop, rightX + rightW, bodyTop + headerH };
    g_app.rcRightPanel = { rightX, bodyTop + headerH + g_app.S(8), rightX + rightW, bodyTop + bodyH - saveBarH - g_app.S(8) };
    g_app.rcBottomSaveBar = { rightX, bodyTop + bodyH - saveBarH, rightX + rightW, bodyTop + bodyH };

    int abY = g_app.rcRightHeader.bottom - g_app.S(34);
    int abX = rightX + g_app.S(14);
    int abH = g_app.S(26);
    MoveWindow(g_app.hwndBtnToggle, abX, abY, g_app.S(88), abH, TRUE); abX += g_app.S(94);
    MoveWindow(g_app.hwndBtnDelete, abX, abY, g_app.S(60), abH, TRUE); abX += g_app.S(66);
    MoveWindow(g_app.hwndBtnHomepage, abX, abY, g_app.S(80), abH, TRUE); abX += g_app.S(86);
    MoveWindow(g_app.hwndBtnCustomCfg, abX, abY, g_app.S(148), abH, TRUE); abX += g_app.S(154);
    MoveWindow(g_app.hwndBtnOpenIni, abX, abY, g_app.S(84), abH, TRUE); abX += g_app.S(90);
    MoveWindow(g_app.hwndBtnUpdateInstalled, abX, abY, g_app.S(88), abH, TRUE);

    MoveWindow(g_app.hwndScrollPanel,
        g_app.rcRightPanel.left,
        g_app.rcRightPanel.top,
        g_app.rcRightPanel.right - g_app.rcRightPanel.left,
        std::max(g_app.S(80), static_cast<int>(g_app.rcRightPanel.bottom - g_app.rcRightPanel.top)),
        TRUE);

    int sbY = g_app.rcBottomSaveBar.top + g_app.S(8);
    int sbH = g_app.S(30);
    MoveWindow(g_app.hwndBtnSave, g_app.rcBottomSaveBar.right - g_app.S(120), sbY, g_app.S(110), sbH, TRUE);
    MoveWindow(g_app.hwndBtnReset, g_app.rcBottomSaveBar.right - g_app.S(236), sbY, g_app.S(108), sbH, TRUE);
    MoveWindow(g_app.hwndCfgStatus, g_app.rcBottomSaveBar.left + g_app.S(12), sbY + g_app.S(6),
        std::max(g_app.S(80), static_cast<int>(g_app.rcBottomSaveBar.right - g_app.rcBottomSaveBar.left) - g_app.S(260)),
        g_app.S(20), TRUE);

    // Catalog tab layout
    vis(g_app.hwndCatSearch, showCat);
    vis(g_app.hwndCatFilter, showCat);
    vis(g_app.hwndCatRefresh, showCat);
    vis(g_app.hwndCatDirectUrl, showCat);
    vis(g_app.hwndCatOpenManifest, showCat);
    vis(g_app.hwndCatLeftHeader, showCat);
    vis(g_app.hwndCatList, showCat);
    vis(g_app.hwndCatProgress, showCat);
    vis(g_app.hwndCatProgressLabel, showCat);
    vis(g_app.hwndCatBtnCancelDl, showCat);

    int catTopH = g_app.S(30);
    int catBtnX = W - pad;
    auto placeCatBtn = [&](HWND h, int w) {
        catBtnX -= w;
        MoveWindow(h, catBtnX, bodyTop, w, g_app.S(27), TRUE);
        catBtnX -= g_app.S(6);
    };
    placeCatBtn(g_app.hwndCatOpenManifest, g_app.S(118));
    placeCatBtn(g_app.hwndCatDirectUrl, g_app.S(126));
    placeCatBtn(g_app.hwndCatRefresh, g_app.S(116));

    int catFilterW = g_app.S(152);
    int catSearchW = std::max(g_app.S(140), catBtnX - pad - catFilterW - g_app.S(6));
    MoveWindow(g_app.hwndCatSearch, pad, bodyTop, catSearchW, g_app.S(27), TRUE);
    MoveWindow(g_app.hwndCatFilter, pad + catSearchW + g_app.S(6), bodyTop, catFilterW, g_app.S(220), TRUE);

    int catBodyTop = bodyTop + catTopH + g_app.S(10);
    int catBodyH = std::max(g_app.S(180), H - catBodyTop - statusH - pad);
    int catLeftW = std::min(g_app.S(460), std::max(g_app.S(320), W / 2 - g_app.S(30)));

    MoveWindow(g_app.hwndCatLeftHeader, pad, catBodyTop, catLeftW, g_app.S(20), TRUE);
    MoveWindow(g_app.hwndCatList, pad, catBodyTop + g_app.S(22), catLeftW, catBodyH - g_app.S(22), TRUE);
    {
        int c1 = g_app.S(58);
        int c2 = g_app.S(104);
        int c3 = g_app.S(66);
        int c0 = std::max(g_app.S(100), catLeftW - c1 - c2 - c3 - g_app.S(24));
        ListView_SetColumnWidth(g_app.hwndCatList, 0, c0);
        ListView_SetColumnWidth(g_app.hwndCatList, 1, c1);
        ListView_SetColumnWidth(g_app.hwndCatList, 2, c2);
        ListView_SetColumnWidth(g_app.hwndCatList, 3, c3);
    }

    int crX = pad + catLeftW + pad;
    int crW = std::max(g_app.S(280), W - crX - pad);
    int progCardH = g_app.S(76);
    g_app.rcCatRightCard = { crX, catBodyTop + g_app.S(22), crX + crW, catBodyTop + catBodyH - progCardH - g_app.S(10) };
    g_app.rcCatProgressCard = { crX, catBodyTop + catBodyH - progCardH, crX + crW, catBodyTop + catBodyH };

    int catActY = g_app.rcCatRightCard.bottom - g_app.S(46);
    int catActX = crX + g_app.S(16);
    MoveWindow(g_app.hwndCatBtnDownload, catActX, catActY, g_app.S(168), g_app.S(32), TRUE);
    catActX += g_app.S(178);
    MoveWindow(g_app.hwndCatBtnHomepage, catActX, catActY + g_app.S(2), g_app.S(92), g_app.S(28), TRUE);
    catActX += g_app.S(100);
    MoveWindow(g_app.hwndCatBtnShowLocal, catActX, catActY + g_app.S(2), g_app.S(116), g_app.S(28), TRUE);

    int px = g_app.rcCatProgressCard.left + g_app.S(14);
    int py = g_app.rcCatProgressCard.top + g_app.S(12);
    int pw = std::max(g_app.S(120), static_cast<int>(g_app.rcCatProgressCard.right - g_app.rcCatProgressCard.left) - g_app.S(124));
    MoveWindow(g_app.hwndCatProgressLabel, px, py, pw + g_app.S(96), g_app.S(20), TRUE);
    MoveWindow(g_app.hwndCatProgress, px, py + g_app.S(26), pw, g_app.S(20), TRUE);
    MoveWindow(g_app.hwndCatBtnCancelDl, px + pw + g_app.S(10), py + g_app.S(23), g_app.S(86), g_app.S(26), TRUE);

    // Bottom status bar
    MoveWindow(g_app.hwndStatusLabel, pad, H - statusH + g_app.S(4), W - pad * 2, g_app.S(19), TRUE);

    if (showInst) {
        bool hasSel = (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size()));
        if (hasSel) {
            const ModEntry& mod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
            ShowWindow(g_app.hwndBtnToggle, SW_SHOW);
            ShowWindow(g_app.hwndBtnDelete, SW_SHOW);
            ShowWindow(g_app.hwndBtnHomepage, mod.homepage.empty() ? SW_HIDE : SW_SHOW);
            ShowWindow(g_app.hwndBtnCustomCfg, mod.HasCustomDialog() ? SW_SHOW : SW_HIDE);
            ShowWindow(g_app.hwndBtnOpenIni, mod.iniPath.empty() ? SW_HIDE : SW_SHOW);
            ShowWindow(g_app.hwndBtnUpdateInstalled, mod.hasUpdate ? SW_SHOW : SW_HIDE);
        } else {
            ShowWindow(g_app.hwndBtnToggle, SW_HIDE);
            ShowWindow(g_app.hwndBtnDelete, SW_HIDE);
            ShowWindow(g_app.hwndBtnHomepage, SW_HIDE);
            ShowWindow(g_app.hwndBtnCustomCfg, SW_HIDE);
            ShowWindow(g_app.hwndBtnOpenIni, SW_HIDE);
            ShowWindow(g_app.hwndBtnUpdateInstalled, SW_HIDE);
        }
        ShowWindow(g_app.hwndCatBtnDownload, SW_HIDE);
        ShowWindow(g_app.hwndCatBtnHomepage, SW_HIDE);
        ShowWindow(g_app.hwndCatBtnShowLocal, SW_HIDE);
    } else {
        ShowWindow(g_app.hwndBtnToggle, SW_HIDE);
        ShowWindow(g_app.hwndBtnDelete, SW_HIDE);
        ShowWindow(g_app.hwndBtnHomepage, SW_HIDE);
        ShowWindow(g_app.hwndBtnCustomCfg, SW_HIDE);
        ShowWindow(g_app.hwndBtnOpenIni, SW_HIDE);
        ShowWindow(g_app.hwndBtnUpdateInstalled, SW_HIDE);
        UpdateCatalogDetailPane();
    }

    UpdateScrollBar();
    InvalidateRect(g_app.hwndMain, nullptr, TRUE);
}

// ============================================================================
// Main Window Painting
// ============================================================================

void PaintCard(HDC hdc, const RECT& rc, COLORREF fillCol, COLORREF borderCol, int radiusPx) {
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    Gdiplus::GraphicsPath path;
    AddRoundRect(path,
        static_cast<Gdiplus::REAL>(rc.left) + 0.5f,
        static_cast<Gdiplus::REAL>(rc.top) + 0.5f,
        static_cast<Gdiplus::REAL>(rc.right - rc.left) - 1.0f,
        static_cast<Gdiplus::REAL>(rc.bottom - rc.top) - 1.0f,
        static_cast<Gdiplus::REAL>(radiusPx));
    Gdiplus::SolidBrush fill(Gdiplus::Color(255, GetRValue(fillCol), GetGValue(fillCol), GetBValue(fillCol)));
    Gdiplus::Pen pen(Gdiplus::Color(255, GetRValue(borderCol), GetGValue(borderCol), GetBValue(borderCol)), 1.0f);
    g.FillPath(&fill, &path);
    g.DrawPath(&pen, &path);
}

void PaintMainWindow(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);

    RECT rc{};
    GetClientRect(hwnd, &rc);
    FillRect(hdc, &rc, g_app.hBrBg);

    HPEN hBorderPen = CreatePen(PS_SOLID, 1, g_theme.border);
    HPEN hSoftPen = CreatePen(PS_SOLID, 1, g_theme.borderSoft);

    // Top toolbar & tab bar backgrounds
    FillRect(hdc, &g_app.rcToolbar, g_app.hBrToolbar);
    FillRect(hdc, &g_app.rcTabBar, g_app.hBrToolbar);

    HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, hSoftPen));
    MoveToEx(hdc, 0, g_app.rcToolbar.bottom - 1, nullptr);
    LineTo(hdc, rc.right, g_app.rcToolbar.bottom - 1);
    SelectObject(hdc, hBorderPen);
    MoveToEx(hdc, 0, g_app.rcTabBar.bottom - 1, nullptr);
    LineTo(hdc, rc.right, g_app.rcTabBar.bottom - 1);
    SelectObject(hdc, oldPen);

    // Brand badge on left of toolbar
    {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

        Gdiplus::GraphicsPath iconPath;
        AddRoundRect(iconPath,
            static_cast<Gdiplus::REAL>(g_app.S(12)),
            static_cast<Gdiplus::REAL>(g_app.S(11)),
            static_cast<Gdiplus::REAL>(g_app.S(32)),
            static_cast<Gdiplus::REAL>(g_app.S(32)),
            static_cast<Gdiplus::REAL>(g_app.S(8)));
        Gdiplus::SolidBrush brandBr(Gdiplus::Color(255, GetRValue(g_theme.launch), GetGValue(g_theme.launch), GetBValue(g_theme.launch)));
        g.FillPath(&brandBr, &iconPath);

        Gdiplus::FontFamily ff(L"Yu Gothic UI");
        Gdiplus::Font fIcon(&ff, static_cast<Gdiplus::REAL>(g_app.S(17)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush whiteBr(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::StringFormat sf;
        sf.SetAlignment(Gdiplus::StringAlignmentCenter);
        sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        g.DrawString(L"E", -1, &fIcon,
            Gdiplus::RectF(static_cast<Gdiplus::REAL>(g_app.S(12)), static_cast<Gdiplus::REAL>(g_app.S(11)),
                           static_cast<Gdiplus::REAL>(g_app.S(32)), static_cast<Gdiplus::REAL>(g_app.S(32))),
            &sf, &whiteBr);
    }

    SetBkMode(hdc, TRANSPARENT);
    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_app.hFontBrand));
    SetTextColor(hdc, g_theme.textPrimary);
    RECT rcBrand = { g_app.S(52), g_app.S(8), g_app.S(240), g_app.S(32) };
    DrawTextW(hdc, L"EducationDLL", -1, &rcBrand, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    SelectObject(hdc, g_app.hFontSmall);
    SetTextColor(hdc, g_theme.textMuted);
    RECT rcSub = { g_app.S(53), g_app.S(30), g_app.S(250), g_app.S(46) };
    std::wstring subText = std::wstring(L"Mod Menu & カタログ  v") + kEduDllVersion;
    DrawTextW(hdc, subText.c_str(), -1, &rcSub, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    SelectObject(hdc, oldFont);

    int cardRad = g_app.S(8);

    if (g_app.activeTab == ActiveTab::Installed) {
        PaintCard(hdc, g_app.rcRightHeader, g_theme.surface, g_theme.border, cardRad);
        PaintCard(hdc, g_app.rcBottomSaveBar, g_theme.surface, g_theme.border, cardRad);

        RECT rcScrollBorder = g_app.rcRightPanel;
        InflateRect(&rcScrollBorder, 1, 1);
        HBRUSH hBorderBr = CreateSolidBrush(g_theme.border);
        FrameRect(hdc, &rcScrollBorder, hBorderBr);
        DeleteObject(hBorderBr);

        if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
            const ModEntry& m = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
            int pad = g_app.S(14);
            int iconSize = g_app.S(56);
            int iconX = g_app.rcRightHeader.left + pad;
            int iconY = g_app.rcRightHeader.top + pad;

            Gdiplus::Graphics g(hdc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

            if (g_app.currentIcon) {
                Gdiplus::GraphicsPath clip;
                AddRoundRect(clip, static_cast<Gdiplus::REAL>(iconX), static_cast<Gdiplus::REAL>(iconY),
                    static_cast<Gdiplus::REAL>(iconSize), static_cast<Gdiplus::REAL>(iconSize),
                    static_cast<Gdiplus::REAL>(g_app.S(10)));
                g.SetClip(&clip);
                g.DrawImage(g_app.currentIcon.get(), iconX, iconY, iconSize, iconSize);
                g.ResetClip();
            } else {
                Gdiplus::GraphicsPath path;
                AddRoundRect(path, static_cast<Gdiplus::REAL>(iconX), static_cast<Gdiplus::REAL>(iconY),
                    static_cast<Gdiplus::REAL>(iconSize), static_cast<Gdiplus::REAL>(iconSize),
                    static_cast<Gdiplus::REAL>(g_app.S(10)));
                COLORREF icCol = m.enabled ? g_theme.primary : g_theme.textMuted;
                Gdiplus::SolidBrush br(Gdiplus::Color(255, GetRValue(icCol), GetGValue(icCol), GetBValue(icCol)));
                g.FillPath(&br, &path);

                Gdiplus::FontFamily ff(L"Yu Gothic UI");
                Gdiplus::Font f(&ff, static_cast<Gdiplus::REAL>(g_app.S(24)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
                Gdiplus::SolidBrush wbr(Gdiplus::Color(255, 255, 255, 255));
                Gdiplus::StringFormat sf;
                sf.SetAlignment(Gdiplus::StringAlignmentCenter);
                sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                std::wstring initial = m.name.empty() ? L"M" : m.name.substr(0, 1);
                g.DrawString(initial.c_str(), -1, &f,
                    Gdiplus::RectF(static_cast<Gdiplus::REAL>(iconX), static_cast<Gdiplus::REAL>(iconY),
                                   static_cast<Gdiplus::REAL>(iconSize), static_cast<Gdiplus::REAL>(iconSize)),
                    &sf, &wbr);
            }

            int textX = iconX + iconSize + g_app.S(14);
            int textRight = g_app.rcRightHeader.right - pad;

            // Title + Badges
            std::wstring title = m.name;
            if (!m.version.empty() && m.version != L"-") title += L"  v" + m.version;
            oldFont = static_cast<HFONT>(SelectObject(hdc, g_app.hFontTitle));
            SetTextColor(hdc, g_theme.textPrimary);
            RECT rcMeasure{ 0, 0, 0, 0 };
            DrawTextW(hdc, title.c_str(), -1, &rcMeasure, DT_LEFT | DT_SINGLELINE | DT_CALCRECT | DT_NOPREFIX);
            int maxTitleW = std::max(g_app.S(80), (textRight - textX) - g_app.S(130));
            int titleW = std::min(static_cast<int>(rcMeasure.right - rcMeasure.left), maxTitleW);
            RECT rcTitle = { textX, iconY - g_app.S(1), textX + titleW, iconY + g_app.S(25) };
            DrawTextW(hdc, title.c_str(), -1, &rcTitle, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            Gdiplus::REAL bx = static_cast<Gdiplus::REAL>(textX + titleW + g_app.S(10));
            Gdiplus::REAL by = static_cast<Gdiplus::REAL>(iconY + g_app.S(2));
            DrawPillBadge(g, bx, by, m.enabled ? L"有効" : L"無効",
                m.enabled ? g_theme.greenBg : g_theme.grayBg,
                m.enabled ? g_theme.greenFg : g_theme.textMuted,
                static_cast<Gdiplus::REAL>(g_app.S(11)), bx);
            if (!m.probeError.empty()) {
                DrawPillBadge(g, bx + static_cast<Gdiplus::REAL>(g_app.S(6)), by, L"保護済",
                    g_theme.dangerBg, g_theme.danger, static_cast<Gdiplus::REAL>(g_app.S(11)), bx);
            } else if (m.hasUpdate) {
                DrawPillBadge(g, bx + static_cast<Gdiplus::REAL>(g_app.S(6)), by, L"更新あり",
                    g_theme.amberBg, g_theme.amber, static_cast<Gdiplus::REAL>(g_app.S(11)), bx);
            } else if (m.SupportsApi()) {
                DrawPillBadge(g, bx + static_cast<Gdiplus::REAL>(g_app.S(6)), by, L"API",
                    g_theme.blueBg, g_theme.blueFg, static_cast<Gdiplus::REAL>(g_app.S(11)), bx);
            }

            SelectObject(hdc, g_app.hFontSmall);
            SetTextColor(hdc, g_theme.textMuted);
            std::wstring meta = L"作者: " + m.author + L"   •   mods\\" + m.fileName;
            RECT rcMeta = { textX, iconY + g_app.S(26), textRight, iconY + g_app.S(43) };
            DrawTextW(hdc, meta.c_str(), -1, &rcMeta, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            SelectObject(hdc, g_app.hFontNormal);
            SetTextColor(hdc, g_theme.textBody);
            RECT rcDesc = { textX, iconY + g_app.S(45), textRight, g_app.rcRightHeader.bottom - g_app.S(40) };
            DrawTextW(hdc, m.description.c_str(), -1, &rcDesc, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(hdc, oldFont);
        } else {
            oldFont = static_cast<HFONT>(SelectObject(hdc, g_app.hFontTitle));
            SetTextColor(hdc, g_theme.textMuted);
            RECT rcEmpty = g_app.rcRightHeader;
            InflateRect(&rcEmpty, -g_app.S(20), -g_app.S(16));
            DrawTextW(hdc, L"Mod が選択されていません", -1, &rcEmpty, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(hdc, oldFont);
        }
    } else {
        // Catalog Tab painting
        PaintCard(hdc, g_app.rcCatRightCard, g_theme.surface, g_theme.border, cardRad);
        PaintCard(hdc, g_app.rcCatProgressCard, g_theme.surface, g_theme.border, cardRad);

        if (g_app.selectedCatalogIndex >= 0 &&
            g_app.selectedCatalogIndex < static_cast<int>(g_app.manifest.mods.size())) {
            const auto& e = g_app.manifest.mods[static_cast<size_t>(g_app.selectedCatalogIndex)];
            int instIdx = FindInstalledIndexForManifest(e);
            bool isInstalled = (instIdx >= 0);
            bool hasUpdate = false;
            std::wstring installedVer;
            if (isInstalled) {
                const auto& m = g_app.allMods[static_cast<size_t>(instIdx)];
                installedVer = m.version;
                if (!m.version.empty() && m.version != L"-" && !e.version.empty() &&
                    edudll::CompareVersions(m.version, e.version) < 0) {
                    hasUpdate = true;
                }
            }

            int pad = g_app.S(18);
            int iconSize = g_app.S(60);
            int iconX = g_app.rcCatRightCard.left + pad;
            int iconY = g_app.rcCatRightCard.top + pad;

            Gdiplus::Graphics g(hdc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

            Gdiplus::GraphicsPath iconPath;
            AddRoundRect(iconPath, static_cast<Gdiplus::REAL>(iconX), static_cast<Gdiplus::REAL>(iconY),
                static_cast<Gdiplus::REAL>(iconSize), static_cast<Gdiplus::REAL>(iconSize),
                static_cast<Gdiplus::REAL>(g_app.S(12)));
            COLORREF icCol = hasUpdate ? g_theme.amber : (isInstalled ? g_theme.launch : g_theme.primary);
            Gdiplus::SolidBrush iconBr(Gdiplus::Color(255, GetRValue(icCol), GetGValue(icCol), GetBValue(icCol)));
            g.FillPath(&iconBr, &iconPath);

            Gdiplus::FontFamily ff(L"Yu Gothic UI");
            Gdiplus::Font fInit(&ff, static_cast<Gdiplus::REAL>(g_app.S(26)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush whiteBr(Gdiplus::Color(255, 255, 255, 255));
            Gdiplus::StringFormat sf;
            sf.SetAlignment(Gdiplus::StringAlignmentCenter);
            sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            std::wstring init = e.name.empty() ? L"M" : e.name.substr(0, 1);
            g.DrawString(init.c_str(), -1, &fInit,
                Gdiplus::RectF(static_cast<Gdiplus::REAL>(iconX), static_cast<Gdiplus::REAL>(iconY),
                               static_cast<Gdiplus::REAL>(iconSize), static_cast<Gdiplus::REAL>(iconSize)),
                &sf, &whiteBr);

            int textX = iconX + iconSize + g_app.S(16);
            int textRight = g_app.rcCatRightCard.right - pad;

            oldFont = static_cast<HFONT>(SelectObject(hdc, g_app.hFontTitle));
            SetTextColor(hdc, g_theme.textPrimary);
            RECT rcT = { textX, iconY, textRight, iconY + g_app.S(28) };
            DrawTextW(hdc, e.name.c_str(), -1, &rcT, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            Gdiplus::REAL bx = static_cast<Gdiplus::REAL>(textX);
            Gdiplus::REAL by = static_cast<Gdiplus::REAL>(iconY + g_app.S(31));
            DrawPillBadge(g, bx, by, e.version.empty() ? L"最新" : (L"v" + e.version), g_theme.blueBg, g_theme.blueFg,
                static_cast<Gdiplus::REAL>(g_app.S(11)), bx);
            DrawPillBadge(g, bx + static_cast<Gdiplus::REAL>(g_app.S(6)), by, e.category, g_theme.grayBg, g_theme.textBody,
                static_cast<Gdiplus::REAL>(g_app.S(11)), bx);
            if (hasUpdate) {
                DrawPillBadge(g, bx + static_cast<Gdiplus::REAL>(g_app.S(6)), by, L"更新あり", g_theme.amberBg, g_theme.amber,
                    static_cast<Gdiplus::REAL>(g_app.S(11)), bx);
            } else if (isInstalled) {
                DrawPillBadge(g, bx + static_cast<Gdiplus::REAL>(g_app.S(6)), by, L"導入済み", g_theme.greenBg, g_theme.greenFg,
                    static_cast<Gdiplus::REAL>(g_app.S(11)), bx);
            } else {
                DrawPillBadge(g, bx + static_cast<Gdiplus::REAL>(g_app.S(6)), by, L"未導入", g_theme.grayBg, g_theme.textMuted,
                    static_cast<Gdiplus::REAL>(g_app.S(11)), bx);
            }

            // Divider
            int divY = iconY + iconSize + g_app.S(16);
            HPEN pOld = static_cast<HPEN>(SelectObject(hdc, hSoftPen));
            MoveToEx(hdc, iconX, divY, nullptr);
            LineTo(hdc, textRight, divY);
            SelectObject(hdc, pOld);

            // Description
            int y = divY + g_app.S(14);
            SelectObject(hdc, g_app.hFontBold);
            SetTextColor(hdc, g_theme.textPrimary);
            RECT rcDh = { iconX, y, textRight, y + g_app.S(20) };
            DrawTextW(hdc, L"概要", -1, &rcDh, DT_LEFT | DT_SINGLELINE);
            y += g_app.S(22);

            SelectObject(hdc, g_app.hFontNormal);
            SetTextColor(hdc, g_theme.textBody);
            int descMaxH = std::max(g_app.S(48), static_cast<int>(g_app.rcCatRightCard.bottom) - g_app.S(180) - y);
            RECT rcDesc = { iconX, y, textRight, y + descMaxH };
            DrawTextW(hdc, e.description.empty() ? L"説明文はありません。" : e.description.c_str(),
                -1, &rcDesc, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
            y += MeasureWrappedTextHeight(hdc, g_app.hFontNormal,
                e.description.empty() ? L"説明文はありません。" : e.description, textRight - iconX) + g_app.S(16);

            // Metadata box
            if (y < g_app.rcCatRightCard.bottom - g_app.S(76)) {
                std::wstring info;
                info += L"作者: " + e.author + L"\n";
                info += L"保存先: mods\\" + e.fileName;
                if (isInstalled && !installedVer.empty() && installedVer != L"-") {
                    info += L"  (導入中: v" + installedVer + L")";
                }
                info += L"\n";
                info += L"サイズ: " + (e.sizeBytes > 0 ? edudll::FormatByteSize(e.sizeBytes) : L"不明（ダウンロード時に取得）") + L"\n";
                info += L"SHA-256 検証: " + std::wstring(e.sha256.empty() ? L"未指定（PE 形式チェックのみ実施）" : L"有効") + L"\n";
                info += L"URL: " + e.downloadUrl;

                SelectObject(hdc, g_app.hFontSmall);
                SetTextColor(hdc, g_theme.textMuted);
                RECT rcInfo = { iconX, y, textRight, g_app.rcCatRightCard.bottom - g_app.S(58) };
                DrawTextW(hdc, info.c_str(), -1, &rcInfo, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
            }
            SelectObject(hdc, oldFont);
        } else {
            oldFont = static_cast<HFONT>(SelectObject(hdc, g_app.hFontTitle));
            SetTextColor(hdc, g_theme.textMuted);
            RECT rcEmpty = g_app.rcCatRightCard;
            InflateRect(&rcEmpty, -g_app.S(24), -g_app.S(20));
            DrawTextW(hdc, L"左のカタログから Mod を選択してください", -1, &rcEmpty, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(hdc, oldFont);
        }
    }

    DeleteObject(hBorderPen);
    DeleteObject(hSoftPen);
    EndPaint(hwnd, &ps);
}

struct AsyncSelfUpdateCheckResult {
    bool ok = false;
    bool silent = false;
    edudll::SelfUpdateInfo info;
    std::wstring errMsg;
};

struct AsyncSelfUpdateDlResult {
    bool ok = false;
    std::wstring zipPath;
    std::wstring version;
    std::wstring errMsg;
};

void StartSelfUpdateCheck(bool silent) {
    if (g_app.checkingSelfUpdate || g_app.downloadingSelfUpdate) return;
    if (g_app.selfUpdateThread.joinable()) g_app.selfUpdateThread.join();

    g_app.checkingSelfUpdate = true;
    g_app.selfUpdateSilent = silent;
    if (g_app.hwndBtnCheckUpdate) {
        EnableWindow(g_app.hwndBtnCheckUpdate, FALSE);
        InvalidateRect(g_app.hwndBtnCheckUpdate, nullptr, TRUE);
    }
    if (!silent) SetStatus(L"EducationDLL の更新を確認しています...");

    HWND hwnd = g_app.hwndMain;
    g_app.selfUpdateThread = std::thread([hwnd, silent]() {
        auto* res = new AsyncSelfUpdateCheckResult();
        res->silent = silent;
        res->ok = edudll::CheckForSelfUpdate(kEduDllRepo, kEduDllVersion, res->info, res->errMsg, &g_app.shuttingDown);
        if (g_app.shuttingDown.load() || !PostMessageW(hwnd, WM_APP_SELF_UPDATE_CHECK_DONE, 0, reinterpret_cast<LPARAM>(res))) {
            delete res;
        }
    });
}

void StartSelfUpdateDownload(const edudll::SelfUpdateInfo& info) {
    if (g_app.downloadingSelfUpdate) return;
    if (g_app.selfUpdateThread.joinable()) g_app.selfUpdateThread.join();

    wchar_t tempDirBuf[MAX_PATH * 2]{};
    GetTempPathW(static_cast<DWORD>(_countof(tempDirBuf)), tempDirBuf);
    std::wstring zipPath = std::wstring(tempDirBuf) + L"EducationDLL_update.zip";

    g_app.downloadingSelfUpdate = true;
    if (g_app.hwndBtnCheckUpdate) {
        EnableWindow(g_app.hwndBtnCheckUpdate, FALSE);
        InvalidateRect(g_app.hwndBtnCheckUpdate, nullptr, TRUE);
    }
    SetStatus(L"EducationDLL " + info.latestVersion + L" をダウンロードしています...");

    HWND hwnd = g_app.hwndMain;
    std::wstring url = info.downloadUrl;
    std::wstring ver = info.latestVersion;
    g_app.selfUpdateThread = std::thread([hwnd, url, zipPath, ver]() {
        auto* res = new AsyncSelfUpdateDlResult();
        res->zipPath = zipPath;
        res->version = ver;
        auto lastPost = GetTickCount64();
        res->ok = edudll::DownloadFileWithProgress(
            url,
            zipPath,
            false,
            L"",
            [&](const edudll::DownloadProgress& prog) {
                ULONGLONG now = GetTickCount64();
                if (now - lastPost >= 100 || (prog.totalBytes > 0 && prog.bytesDownloaded >= prog.totalBytes)) {
                    lastPost = now;
                    auto* p = new edudll::DownloadProgress(prog);
                    if (g_app.shuttingDown.load() || !PostMessageW(hwnd, WM_APP_SELF_UPDATE_PROGRESS, 0, reinterpret_cast<LPARAM>(p))) {
                        delete p;
                    }
                }
            },
            &g_app.shuttingDown,
            res->errMsg);
        if (res->ok && !edudll::IsValidZipFile(zipPath)) {
            DeleteFileW(zipPath.c_str());
            res->ok = false;
            res->errMsg = L"ダウンロードされたファイルは有効な ZIP アーカイブではありません。";
        }
        if (g_app.shuttingDown.load() || !PostMessageW(hwnd, WM_APP_SELF_UPDATE_DL_DONE, 0, reinterpret_cast<LPARAM>(res))) {
            delete res;
        }
    });
}

// ============================================================================
// Main Window Procedure
// ============================================================================

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_app.hwndMain = hwnd;
            g_app.dpi = GetDpiForWindow(hwnd);
            if (g_app.dpi == 0) g_app.dpi = 96;
            g_app.RecreateFonts();

            LoadThemeSetting();
            g_app.RecreateThemeBrushes();
            ApplyDarkTitleBarAndScrollbars(hwnd, g_theme.isDark);

            auto mkBtn = [&](const wchar_t* text, int id, DWORD extra = 0) {
                HWND h = CreateWindowExW(0, L"BUTTON", text,
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | extra,
                    0, 0, 100, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_app.hInst, nullptr);
                SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
                return h;
            };
            auto mkOwnerBtn = [&](const wchar_t* text, int id) {
                HWND h = CreateWindowExW(0, L"BUTTON", text,
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                    0, 0, 100, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_app.hInst, nullptr);
                SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontBold), TRUE);
                return h;
            };

            // Top toolbar
            g_app.hwndBtnAdd = mkBtn(L"+ DLL追加", IDC_BTN_ADD_MOD);
            g_app.hwndBtnOpenMods = mkBtn(L"mods フォルダ", IDC_BTN_OPEN_MODS);
            g_app.hwndBtnRefresh = mkBtn(L"再読み込み", IDC_BTN_REFRESH);
            g_app.hwndBtnCheckUpdate = mkBtn(L"更新確認", IDC_BTN_CHECK_UPDATE);
            g_app.hwndBtnTheme = mkBtn(g_theme.isDark ? L"☀ ライト" : L"🌙 ダーク", IDC_BTN_THEME);
            g_app.hwndBtnLauncherCfg = mkBtn(L"設定", IDC_BTN_LAUNCHER_CFG);
            g_app.hwndBtnLaunchMc = mkOwnerBtn(L"▶ Minecraft 起動", IDC_BTN_LAUNCH_MC);

            // Tab bar
            g_app.hwndTabInstalled = mkOwnerBtn(L"インストール済み", IDC_TAB_INSTALLED);
            g_app.hwndTabCatalog = mkOwnerBtn(L"Mod を探す / ダウンロード", IDC_TAB_CATALOG);
            g_app.hwndManifestSrcLabel = CreateWindowExW(0, L"STATIC", L"",
                WS_CHILD | WS_VISIBLE | SS_RIGHT | SS_ENDELLIPSIS,
                0, 0, 200, 18, hwnd, reinterpret_cast<HMENU>(IDC_MANIFEST_SRC_LABEL), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndManifestSrcLabel, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontSmall), TRUE);

            // Installed tab controls
            g_app.hwndSearch = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                0, 0, 200, 26, hwnd, reinterpret_cast<HMENU>(IDC_SEARCH_EDIT), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndSearch, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            SendMessageW(g_app.hwndSearch, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Mod を検索... (Ctrl+F)"));

            g_app.hwndFilterCombo = CreateWindowExW(0, L"COMBOBOX", nullptr,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
                0, 0, 120, 200, hwnd, reinterpret_cast<HMENU>(IDC_FILTER_COMBO), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndFilterCombo, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            for (const wchar_t* opt : { L"すべて", L"有効のみ", L"無効のみ", L"API対応", L"更新あり" }) {
                SendMessageW(g_app.hwndFilterCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(opt));
            }
            SendMessageW(g_app.hwndFilterCombo, CB_SETCURSEL, 0, 0);

            g_app.hwndLeftHeader = CreateWindowExW(0, L"STATIC", L"インストール済み Mod",
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                0, 0, 200, 20, hwnd, reinterpret_cast<HMENU>(IDC_LEFT_HEADER), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndLeftHeader, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontBold), TRUE);

            g_app.hwndModList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                0, 0, 200, 300, hwnd, reinterpret_cast<HMENU>(IDC_MOD_LIST), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndModList, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            ListView_SetExtendedListViewStyle(g_app.hwndModList,
                LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_CHECKBOXES);
            SetWindowTheme(g_app.hwndModList, L"Explorer", nullptr);
            {
                LVCOLUMNW col{};
                col.mask = LVCF_TEXT | LVCF_WIDTH;
                col.pszText = const_cast<LPWSTR>(L"Mod 名"); col.cx = g_app.S(160); ListView_InsertColumn(g_app.hwndModList, 0, &col);
                col.pszText = const_cast<LPWSTR>(L"Ver");    col.cx = g_app.S(56);  ListView_InsertColumn(g_app.hwndModList, 1, &col);
                col.pszText = const_cast<LPWSTR>(L"設定");   col.cx = g_app.S(46);  ListView_InsertColumn(g_app.hwndModList, 2, &col);
                col.pszText = const_cast<LPWSTR>(L"状態");   col.cx = g_app.S(48);  ListView_InsertColumn(g_app.hwndModList, 3, &col);
            }

            g_app.hwndBtnToggle = mkBtn(L"無効にする", IDC_BTN_TOGGLE_MOD);
            g_app.hwndBtnDelete = mkBtn(L"削除", IDC_BTN_DELETE_MOD);
            g_app.hwndBtnHomepage = mkBtn(L"Webサイト", IDC_BTN_HOMEPAGE);
            g_app.hwndBtnCustomCfg = mkBtn(L"カスタム設定画面を開く...", IDC_BTN_OPEN_CUSTOM_CFG);
            g_app.hwndBtnOpenIni = mkBtn(L".ini を開く", IDC_BTN_OPEN_INI);
            g_app.hwndBtnUpdateInstalled = mkBtn(L"更新する", IDC_BTN_UPDATE_INSTALLED);

            g_app.hwndScrollPanel = CreateWindowExW(0, kScrollPanelClass, L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN,
                0, 0, 400, 300, hwnd, nullptr, g_app.hInst, nullptr);

            g_app.hwndBtnSave = mkOwnerBtn(L"設定を保存", IDC_BTN_SAVE_CFG);
            g_app.hwndBtnReset = mkBtn(L"初期値に戻す", IDC_BTN_RESET_CFG);
            g_app.hwndCfgStatus = CreateWindowExW(0, L"STATIC", L"",
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                0, 0, 200, 20, hwnd, reinterpret_cast<HMENU>(IDC_CFG_STATUS_LABEL), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndCfgStatus, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontSmall), TRUE);

            // Catalog tab controls
            g_app.hwndCatSearch = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL,
                0, 0, 200, 26, hwnd, reinterpret_cast<HMENU>(IDC_CAT_SEARCH), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndCatSearch, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            SendMessageW(g_app.hwndCatSearch, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"カタログを検索... (名前 / 作者 / タグ)"));

            g_app.hwndCatFilter = CreateWindowExW(0, L"COMBOBOX", nullptr,
                WS_CHILD | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                0, 0, 150, 200, hwnd, reinterpret_cast<HMENU>(IDC_CAT_FILTER), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndCatFilter, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            SendMessageW(g_app.hwndCatFilter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"すべてのカテゴリ"));
            SendMessageW(g_app.hwndCatFilter, CB_SETCURSEL, 0, 0);

            g_app.hwndCatRefresh = mkBtn(L"マニフェスト更新", IDC_CAT_REFRESH);
            g_app.hwndCatDirectUrl = mkBtn(L"URLから直接DL...", IDC_CAT_DIRECT_URL);
            g_app.hwndCatOpenManifest = mkBtn(L"manifest を開く", IDC_CAT_OPEN_MANIFEST);

            g_app.hwndCatLeftHeader = CreateWindowExW(0, L"STATIC", L"カタログ Mod",
                WS_CHILD | SS_LEFT, 0, 0, 200, 20, hwnd, reinterpret_cast<HMENU>(IDC_CAT_LEFT_HEADER), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndCatLeftHeader, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontBold), TRUE);

            g_app.hwndCatList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                0, 0, 300, 300, hwnd, reinterpret_cast<HMENU>(IDC_CAT_LIST), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndCatList, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            ListView_SetExtendedListViewStyle(g_app.hwndCatList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
            SetWindowTheme(g_app.hwndCatList, L"Explorer", nullptr);
            {
                LVCOLUMNW col{};
                col.mask = LVCF_TEXT | LVCF_WIDTH;
                col.pszText = const_cast<LPWSTR>(L"Mod 名");   col.cx = g_app.S(160); ListView_InsertColumn(g_app.hwndCatList, 0, &col);
                col.pszText = const_cast<LPWSTR>(L"Ver");      col.cx = g_app.S(58);  ListView_InsertColumn(g_app.hwndCatList, 1, &col);
                col.pszText = const_cast<LPWSTR>(L"カテゴリ"); col.cx = g_app.S(104); ListView_InsertColumn(g_app.hwndCatList, 2, &col);
                col.pszText = const_cast<LPWSTR>(L"状態");     col.cx = g_app.S(66);  ListView_InsertColumn(g_app.hwndCatList, 3, &col);
            }

            g_app.hwndCatBtnDownload = mkOwnerBtn(L"ダウンロードして導入", IDC_CAT_BTN_DOWNLOAD);
            g_app.hwndCatBtnHomepage = mkBtn(L"Webサイト", IDC_CAT_BTN_HOMEPAGE);
            g_app.hwndCatBtnShowLocal = mkBtn(L"ローカルで表示", IDC_CAT_BTN_SHOW_LOCAL);

            g_app.hwndCatProgressLabel = CreateWindowExW(0, L"STATIC", L"待機中（ダウンロードしたい Mod を選択してください）",
                WS_CHILD | SS_LEFT | SS_ENDELLIPSIS, 0, 0, 300, 20, hwnd, reinterpret_cast<HMENU>(IDC_CAT_PROGRESS_LABEL), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndCatProgressLabel, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontSmall), TRUE);

            g_app.hwndCatProgress = CreateWindowExW(0, PROGRESS_CLASSW, nullptr,
                WS_CHILD | PBS_SMOOTH, 0, 0, 300, 20, hwnd, reinterpret_cast<HMENU>(IDC_CAT_PROGRESS), g_app.hInst, nullptr);
            g_app.hwndCatBtnCancelDl = mkBtn(L"キャンセル", IDC_CAT_BTN_CANCEL_DL);
            EnableWindow(g_app.hwndCatBtnCancelDl, FALSE);

            // Status bar
            g_app.hwndStatusLabel = CreateWindowExW(0, L"STATIC",
                L"ヒント: .dll ファイルをドラッグ＆ドロップして追加できます。Ctrl+S: 保存 / Ctrl+F: 検索 / F5: 再読み込み",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS,
                0, 0, 400, 20, hwnd, reinterpret_cast<HMENU>(IDC_STATUS_LABEL), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndStatusLabel, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontSmall), TRUE);

            DragAcceptFiles(hwnd, TRUE);
            ApplyThemeToApp();
            LoadLocalManifestNow();
            LayoutMainWindow();
            RefreshMods();
            RefreshManifestAsync(false);
            StartSelfUpdateCheck(true);
            if (g_app.launchedAfterUpdate) {
                SetStatus(L"✓ EducationDLL のアップデートが完了しました (v" + std::wstring(kEduDllVersion) + L")。");
            }
            return 0;
        }
        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (dis && dis->CtlType == ODT_BUTTON) {
                DrawModernButton(dis);
                return TRUE;
            }
            break;
        }
        case WM_SIZE:
            LayoutMainWindow();
            return 0;
        case WM_DROPFILES: {
            HDROP hDrop = reinterpret_cast<HDROP>(wParam);
            UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
            std::vector<std::wstring> files;
            for (UINT i = 0; i < count; ++i) {
                UINT len = DragQueryFileW(hDrop, i, nullptr, 0);
                std::wstring path(len + 1, L'\0');
                DragQueryFileW(hDrop, i, path.data(), len + 1);
                path.resize(len);
                files.push_back(std::move(path));
            }
            DragFinish(hDrop);
            InstallDllFiles(files);
            return 0;
        }
        case WM_APP_DOWNLOAD_PROGRESS: {
            std::unique_ptr<edudll::DownloadProgress> p(reinterpret_cast<edudll::DownloadProgress*>(lParam));
            if (p) {
                if (p->totalBytes > 0) {
                    int pct = static_cast<int>(std::min<uint64_t>(100, (p->bytesDownloaded * 100) / p->totalBytes));
                    SendMessageW(g_app.hwndCatProgress, PBM_SETPOS, static_cast<WPARAM>(pct), 0);
                    std::wstring txt = g_app.downloadingName + L" をダウンロード中: " +
                        edudll::FormatByteSize(p->bytesDownloaded) + L" / " +
                        edudll::FormatByteSize(p->totalBytes) + L" (" + std::to_wstring(pct) + L"%)";
                    SetWindowTextW(g_app.hwndCatProgressLabel, txt.c_str());
                } else {
                    std::wstring txt = g_app.downloadingName + L" をダウンロード中: " +
                        edudll::FormatByteSize(p->bytesDownloaded);
                    SetWindowTextW(g_app.hwndCatProgressLabel, txt.c_str());
                }
            }
            return 0;
        }
        case WM_APP_DOWNLOAD_DONE: {
            std::unique_ptr<AsyncDownloadResult> res(reinterpret_cast<AsyncDownloadResult*>(lParam));
            if (g_app.downloadThread.joinable()) g_app.downloadThread.join();
            g_app.downloading.store(false);
            EnableWindow(g_app.hwndCatDirectUrl, TRUE);
            EnableWindow(g_app.hwndCatBtnCancelDl, FALSE);

            if (res && res->ok) {
                SendMessageW(g_app.hwndCatProgress, PBM_SETPOS, 100, 0);
                SetWindowTextW(g_app.hwndCatProgressLabel, (L"✓ " + res->modName + L" の導入が完了しました (mods\\" + res->fileName + L")").c_str());
                SetStatus(res->modName + L" をダウンロードして mods\\" + res->fileName + L" に配置しました。");
                RefreshMods(res->fileName);
            } else if (res && res->canceled) {
                SendMessageW(g_app.hwndCatProgress, PBM_SETPOS, 0, 0);
                SetWindowTextW(g_app.hwndCatProgressLabel, L"ダウンロードをキャンセルしました。");
                SetStatus(L"ダウンロードをキャンセルしました。");
            } else {
                SendMessageW(g_app.hwndCatProgress, PBM_SETPOS, 0, 0);
                std::wstring err = res ? res->errMsg : L"不明なエラー";
                std::wstring modName = res ? res->modName : L"";
                SetWindowTextW(g_app.hwndCatProgressLabel, L"ダウンロードに失敗しました。");
                SetStatus(L"ダウンロードエラー: " + modName);
                MessageBoxW(hwnd, (L"ダウンロードに失敗しました:\n\n" + err).c_str(),
                    L"EducationDLL - ダウンロードエラー", MB_OK | MB_ICONERROR);
            }
            UpdateCatalogDetailPane();
            return 0;
        }
        case WM_APP_SELF_UPDATE_PROGRESS: {
            std::unique_ptr<edudll::DownloadProgress> p(reinterpret_cast<edudll::DownloadProgress*>(lParam));
            if (p) {
                if (p->totalBytes > 0) {
                    int pct = static_cast<int>(std::min<uint64_t>(100, (p->bytesDownloaded * 100) / p->totalBytes));
                    SetStatus(L"EducationDLL アップデートをダウンロード中: " +
                        edudll::FormatByteSize(p->bytesDownloaded) + L" / " +
                        edudll::FormatByteSize(p->totalBytes) + L" (" + std::to_wstring(pct) + L"%)");
                } else {
                    SetStatus(L"EducationDLL アップデートをダウンロード中: " + edudll::FormatByteSize(p->bytesDownloaded));
                }
            }
            return 0;
        }
        case WM_APP_MANIFEST_DONE: {
            std::unique_ptr<AsyncManifestResult> res(reinterpret_cast<AsyncManifestResult*>(lParam));
            if (g_app.manifestThread.joinable()) g_app.manifestThread.join();
            g_app.loadingManifest = false;
            EnableWindow(g_app.hwndCatRefresh, TRUE);

            if (res && res->ok) {
                g_app.manifest = std::move(res->manifest);
                CrossReferenceManifest();
                PopulateModListView();
                PopulateCatalogListView();
                SetStatus(L"最新マニフェスト & バージョン情報を取得しました (" + std::to_wstring(g_app.manifest.mods.size()) + L" 件)。");
            } else {
                std::wstring err = res ? res->errMsg : L"不明なエラー";
                if (res && !res->silent) {
                    MessageBoxW(hwnd, (L"マニフェストの取得に失敗しました。\nローカルの mods_manifest.json を使用します。\n\n" + err).c_str(),
                        L"EducationDLL - マニフェスト更新", MB_OK | MB_ICONWARNING);
                }
                LoadLocalManifestNow();
                SetStatus(L"オフラインのためローカルマニフェストを使用しています。");
            }
            return 0;
        }
        case WM_APP_SELF_UPDATE_CHECK_DONE: {
            std::unique_ptr<AsyncSelfUpdateCheckResult> res(reinterpret_cast<AsyncSelfUpdateCheckResult*>(lParam));
            if (g_app.selfUpdateThread.joinable()) g_app.selfUpdateThread.join();
            g_app.checkingSelfUpdate = false;
            if (g_app.hwndBtnCheckUpdate) {
                EnableWindow(g_app.hwndBtnCheckUpdate, TRUE);
                InvalidateRect(g_app.hwndBtnCheckUpdate, nullptr, TRUE);
            }

            if (!res || !res->ok) {
                if (res && !res->silent) {
                    MessageBoxW(hwnd, (L"更新の確認に失敗しました:\n\n" + res->errMsg).c_str(),
                        L"EducationDLL - 更新確認", MB_OK | MB_ICONWARNING);
                    if (IsWindow(hwnd)) SetStatus(L"更新の確認に失敗しました。");
                }
                return 0;
            }

            if (!res->info.updateAvailable) {
                if (!res->silent) {
                    MessageBoxW(hwnd,
                        (L"お使いの EducationDLL (v" + std::wstring(kEduDllVersion) + L") は最新版です。\n最新リリース: " +
                         res->info.latestVersion).c_str(),
                        L"EducationDLL - 更新確認", MB_OK | MB_ICONINFORMATION);
                    if (IsWindow(hwnd)) SetStatus(L"EducationDLL は最新版です (v" + std::wstring(kEduDllVersion) + L")。");
                }
                return 0;
            }

            // Update is available!
            if (g_app.hwndBtnCheckUpdate) {
                SetWindowTextW(g_app.hwndBtnCheckUpdate, L"更新あり!");
                InvalidateRect(g_app.hwndBtnCheckUpdate, nullptr, TRUE);
            }
            SetStatus(L"EducationDLL の新しいバージョン " + res->info.latestVersion + L" が利用可能です。");

            if (!res->info.downloadUrl.empty()) {
                std::wstring updMsg = L"EducationDLL の新しいバージョンが公開されています。\n\n"
                                      L"現在: v" + std::wstring(kEduDllVersion) + L"\n"
                                      L"最新: " + res->info.latestVersion + L"\n"
                                      L"アセット: " + res->info.assetName;
                if (res->info.assetSize > 0) {
                    updMsg += L" (" + edudll::FormatByteSize(res->info.assetSize) + L")";
                }
                updMsg += L"\n\n今すぐ自動でダウンロードして更新しますか？\n"
                          L"（※ config.ini と mods フォルダの中身は保持されます）";
                int ans = MessageBoxW(hwnd, updMsg.c_str(), L"EducationDLL - アップデート", MB_YESNO | MB_ICONINFORMATION);
                if (!IsWindow(hwnd)) return 0;
                if (ans == IDYES) {
                    StartSelfUpdateDownload(res->info);
                }
            } else if (!res->silent && !res->info.releaseUrl.empty()) {
                int ans = MessageBoxW(hwnd,
                    (L"新しいバージョン " + res->info.latestVersion +
                     L" が公開されていますが、配布 ZIP アセットが見つかりませんでした。\nリリースページを開きますか？").c_str(),
                    L"EducationDLL - アップデート", MB_YESNO | MB_ICONINFORMATION);
                if (!IsWindow(hwnd)) return 0;
                if (ans == IDYES) {
                    ShellExecuteW(hwnd, L"open", res->info.releaseUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
            return 0;
        }
        case WM_APP_SELF_UPDATE_DL_DONE: {
            std::unique_ptr<AsyncSelfUpdateDlResult> res(reinterpret_cast<AsyncSelfUpdateDlResult*>(lParam));
            if (g_app.selfUpdateThread.joinable()) g_app.selfUpdateThread.join();
            g_app.downloadingSelfUpdate = false;
            if (g_app.hwndBtnCheckUpdate) EnableWindow(g_app.hwndBtnCheckUpdate, TRUE);

            if (!res || !res->ok) {
                MessageBoxW(hwnd, (L"アップデートのダウンロードに失敗しました:\n\n" +
                    (res ? res->errMsg : L"不明なエラー")).c_str(),
                    L"EducationDLL - アップデートエラー", MB_OK | MB_ICONERROR);
                SetStatus(L"アップデートのダウンロードに失敗しました。");
                return 0;
            }

            std::wstring err;
            if (!edudll::LaunchSelfUpdaterFromZip(res->zipPath, g_app.exeDir, GetCurrentProcessId(), err)) {
                MessageBoxW(hwnd, (L"アップデータの起動に失敗しました:\n\n" + err).c_str(),
                    L"EducationDLL - アップデートエラー", MB_OK | MB_ICONERROR);
                return 0;
            }

            // Close option.exe immediately so the updater script can overwrite binaries and relaunch.
            g_app.configDirty = false;
            DestroyWindow(hwnd);
            return 0;
        }
        case WM_NOTIFY: {
            auto* hdr = reinterpret_cast<NMHDR*>(lParam);
            if (!hdr) return 0;

            // Custom Draw for colored status in both ListViews
            if (hdr->code == NM_CUSTOMDRAW && (hdr->idFrom == IDC_MOD_LIST || hdr->idFrom == IDC_CAT_LIST)) {
                auto* cd = reinterpret_cast<NMLVCUSTOMDRAW*>(lParam);
                if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
                    return CDRF_NOTIFYITEMDRAW;
                }
                if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                    return CDRF_NOTIFYSUBITEMDRAW;
                }
                if (cd->nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM)) {
                    size_t row = static_cast<size_t>(cd->nmcd.dwItemSpec);
                    if (hdr->idFrom == IDC_MOD_LIST && row < g_app.filteredIndices.size()) {
                        const auto& m = g_app.allMods[g_app.filteredIndices[row]];
                        cd->clrTextBk = g_theme.listBg;
                        if (!m.probeError.empty() && cd->iSubItem == 3) {
                            cd->clrText = g_theme.danger;
                        } else if (!m.enabled) {
                            cd->clrText = g_theme.textMuted;
                        } else if (cd->iSubItem == 3 && m.hasUpdate) {
                            cd->clrText = g_theme.amber;
                        } else if (cd->iSubItem == 3 && m.enabled) {
                            cd->clrText = g_theme.greenFg;
                        } else if (cd->iSubItem == 2 && m.SupportsApi()) {
                            cd->clrText = g_theme.primary;
                        } else {
                            cd->clrText = g_theme.textPrimary;
                        }
                        return CDRF_DODEFAULT;
                    }
                    if (hdr->idFrom == IDC_CAT_LIST && row < g_app.catFilteredIndices.size()) {
                        cd->clrTextBk = g_theme.listBg;
                        if (cd->iSubItem == 3) {
                            const auto& e = g_app.manifest.mods[g_app.catFilteredIndices[row]];
                            int instIdx = FindInstalledIndexForManifest(e);
                            if (instIdx >= 0) {
                                const auto& m = g_app.allMods[static_cast<size_t>(instIdx)];
                                if (!m.version.empty() && m.version != L"-" && !e.version.empty() &&
                                    edudll::CompareVersions(m.version, e.version) < 0) {
                                    cd->clrText = g_theme.amber;
                                } else {
                                    cd->clrText = g_theme.greenFg;
                                }
                            } else {
                                cd->clrText = g_theme.textMuted;
                            }
                        } else {
                            cd->clrText = g_theme.textPrimary;
                        }
                        return CDRF_DODEFAULT;
                    }
                }
                return CDRF_DODEFAULT;
            }

            // Right-click context menu on Installed Mod List
            if (hdr->idFrom == IDC_MOD_LIST && hdr->code == NM_RCLICK) {
                auto* nm = reinterpret_cast<NMITEMACTIVATE*>(lParam);
                if (nm->iItem >= 0 && nm->iItem < static_cast<int>(g_app.filteredIndices.size())) {
                    size_t modIdx = g_app.filteredIndices[static_cast<size_t>(nm->iItem)];
                    const auto& m = g_app.allMods[modIdx];
                    HMENU hMenu = CreatePopupMenu();
                    AppendMenuW(hMenu, MF_STRING, IDM_CTX_TOGGLE, m.enabled ? L"無効にする" : L"有効にする");
                    AppendMenuW(hMenu, MF_STRING, IDM_CTX_REVEAL, L"エクスプローラーで表示");
                    if (!m.iniPath.empty()) {
                        AppendMenuW(hMenu, MF_STRING, IDM_CTX_OPEN_INI, L".ini ファイルを開く");
                    }
                    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(hMenu, MF_STRING, IDM_CTX_DELETE, L"削除...");
                    POINT pt{};
                    GetCursorPos(&pt);
                    int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, nullptr);
                    DestroyMenu(hMenu);
                    if (cmd == IDM_CTX_TOGGLE) {
                        if (ToggleModEnabled(modIdx, !m.enabled)) {
                            PopulateModListView(m.baseDllName);
                        }
                    } else if (cmd == IDM_CTX_REVEAL) {
                        RevealModInExplorer(m);
                    } else if (cmd == IDM_CTX_OPEN_INI && !m.iniPath.empty()) {
                        ShellExecuteW(hwnd, L"open", m.iniPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    } else if (cmd == IDM_CTX_DELETE) {
                        g_app.selectedModIndex = static_cast<int>(modIdx);
                        HandleDeleteSelectedMod();
                    }
                }
                return 0;
            }

            // Installed List selection / checkbox
            if (hdr->idFrom == IDC_MOD_LIST && hdr->code == LVN_ITEMCHANGED && !g_app.updatingList) {
                auto* nm = reinterpret_cast<NMLISTVIEW*>(lParam);
                if ((nm->uChanged & LVIF_STATE) && ((nm->uNewState & LVIS_SELECTED) != (nm->uOldState & LVIS_SELECTED))) {
                    if ((nm->uNewState & LVIS_SELECTED) && nm->iItem >= 0 &&
                        nm->iItem < static_cast<int>(g_app.filteredIndices.size())) {
                        int newIdx = static_cast<int>(g_app.filteredIndices[static_cast<size_t>(nm->iItem)]);
                        if (newIdx != g_app.selectedModIndex) {
                            if (!ConfirmDiscardDirtyChanges()) {
                                g_app.updatingList = true;
                                for (size_t r = 0; r < g_app.filteredIndices.size(); ++r) {
                                    bool sel = (static_cast<int>(g_app.filteredIndices[r]) == g_app.selectedModIndex);
                                    ListView_SetItemState(g_app.hwndModList, static_cast<int>(r),
                                        sel ? (LVIS_SELECTED | LVIS_FOCUSED) : 0, LVIS_SELECTED | LVIS_FOCUSED);
                                }
                                g_app.updatingList = false;
                                return 0;
                            }
                            g_app.selectedModIndex = newIdx;
                            UpdateRightPaneForSelection();
                        }
                    }
                }
                UINT oldCheck = (nm->uOldState & LVIS_STATEIMAGEMASK) >> 12;
                UINT newCheck = (nm->uNewState & LVIS_STATEIMAGEMASK) >> 12;
                if (oldCheck != 0 && newCheck != 0 && oldCheck != newCheck) {
                    if (nm->iItem >= 0 && nm->iItem < static_cast<int>(g_app.filteredIndices.size())) {
                        size_t modIdx = g_app.filteredIndices[static_cast<size_t>(nm->iItem)];
                        bool wantEnabled = (newCheck == 2);
                        if (!ToggleModEnabled(modIdx, wantEnabled)) {
                            g_app.updatingList = true;
                            ListView_SetCheckState(g_app.hwndModList, nm->iItem, g_app.allMods[modIdx].enabled ? TRUE : FALSE);
                            g_app.updatingList = false;
                        } else {
                            int enabledCount = 0;
                            int updateCount = 0;
                            for (const auto& m : g_app.allMods) {
                                if (m.enabled) ++enabledCount;
                                if (m.hasUpdate) ++updateCount;
                            }
                            std::wstring headerText = L"インストール済み Mod (" + std::to_wstring(enabledCount) +
                                                      L" / " + std::to_wstring(g_app.allMods.size()) + L" 有効";
                            if (updateCount > 0) headerText += L"・" + std::to_wstring(updateCount) + L" 件更新あり";
                            headerText += L")";
                            SetWindowTextW(g_app.hwndLeftHeader, headerText.c_str());
                            ListView_SetItemText(g_app.hwndModList, nm->iItem, 3,
                                const_cast<LPWSTR>(g_app.allMods[modIdx].hasUpdate ? L"更新" : (wantEnabled ? L"有効" : L"無効")));
                            InvalidateRect(g_app.hwndTabInstalled, nullptr, TRUE);
                            if (g_app.selectedModIndex == static_cast<int>(modIdx)) {
                                InvalidateRect(g_app.hwndMain, &g_app.rcRightHeader, TRUE);
                                SetWindowTextW(g_app.hwndBtnToggle, wantEnabled ? L"無効にする" : L"有効にする");
                            }
                        }
                    }
                }
            }

            // Catalog List selection
            if (hdr->idFrom == IDC_CAT_LIST && hdr->code == LVN_ITEMCHANGED) {
                auto* nm = reinterpret_cast<NMLISTVIEW*>(lParam);
                if ((nm->uChanged & LVIF_STATE) && (nm->uNewState & LVIS_SELECTED)) {
                    if (nm->iItem >= 0 && nm->iItem < static_cast<int>(g_app.catFilteredIndices.size())) {
                        g_app.selectedCatalogIndex = static_cast<int>(g_app.catFilteredIndices[static_cast<size_t>(nm->iItem)]);
                        UpdateCatalogDetailPane();
                    }
                }
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);

            if ((id == IDC_SEARCH_EDIT && code == EN_CHANGE) || (id == IDC_FILTER_COMBO && code == CBN_SELCHANGE)) {
                std::wstring keep;
                if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
                    keep = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)].baseDllName;
                }
                PopulateModListView(keep);
                return 0;
            }
            if ((id == IDC_CAT_SEARCH && code == EN_CHANGE) || (id == IDC_CAT_FILTER && code == CBN_SELCHANGE)) {
                std::wstring keep;
                if (g_app.selectedCatalogIndex >= 0 && g_app.selectedCatalogIndex < static_cast<int>(g_app.manifest.mods.size())) {
                    keep = g_app.manifest.mods[static_cast<size_t>(g_app.selectedCatalogIndex)].fileName;
                }
                PopulateCatalogListView(keep);
                return 0;
            }
            if (code == BN_CLICKED) {
                switch (id) {
                    case IDC_TAB_INSTALLED:
                        if (g_app.activeTab != ActiveTab::Installed) {
                            g_app.activeTab = ActiveTab::Installed;
                            LayoutMainWindow();
                            UpdateRightPaneForSelection();
                        }
                        return 0;
                    case IDC_TAB_CATALOG:
                        if (g_app.activeTab != ActiveTab::Catalog) {
                            if (!ConfirmDiscardDirtyChanges()) return 0;
                            g_app.activeTab = ActiveTab::Catalog;
                            LayoutMainWindow();
                        }
                        return 0;
                    case IDC_BTN_THEME: {
                        g_app.themeMode = g_theme.isDark ? ThemeMode::Light : ThemeMode::Dark;
                        SaveThemeSetting();
                        ApplyThemeToApp();
                        SetStatus(g_theme.isDark ? L"ダークモードに切り替えました。" : L"ライトモードに切り替えました。");
                        return 0;
                    }
                    case IDC_BTN_ADD_MOD:
                        HandleAddModButton();
                        return 0;
                    case IDC_BTN_OPEN_MODS:
                        ShellExecuteW(hwnd, L"open", g_app.modsDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        return 0;
                    case IDC_BTN_REFRESH:
                        RefreshMods();
                        SetStatus(L"Mod 一覧を再読み込みしました。");
                        return 0;
                    case IDC_BTN_CHECK_UPDATE:
                        StartSelfUpdateCheck(false);
                        return 0;
                    case IDC_BTN_LAUNCHER_CFG:
                        OpenLauncherSettingsDialog();
                        return 0;
                    case IDC_BTN_LAUNCH_MC: {
                        std::wstring launcherPath = g_app.exeDir + L"\\EducationDLL.exe";
                        if (!FileExists(launcherPath)) {
                            MessageBoxW(hwnd, (L"EducationDLL.exe が見つかりません:\n" + launcherPath).c_str(),
                                L"EducationDLL - エラー", MB_OK | MB_ICONERROR);
                        } else {
                            ShellExecuteW(hwnd, L"open", launcherPath.c_str(), nullptr, g_app.exeDir.c_str(), SW_SHOWNORMAL);
                            SetStatus(L"EducationDLL.exe を起動しました。");
                        }
                        return 0;
                    }
                    case IDC_BTN_TOGGLE_MOD: {
                        if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
                            size_t idx = static_cast<size_t>(g_app.selectedModIndex);
                            bool want = !g_app.allMods[idx].enabled;
                            if (ToggleModEnabled(idx, want)) {
                                PopulateModListView(g_app.allMods[idx].baseDllName);
                            }
                        }
                        return 0;
                    }
                    case IDC_BTN_DELETE_MOD:
                        HandleDeleteSelectedMod();
                        return 0;
                    case IDC_BTN_HOMEPAGE: {
                        if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
                            const auto& url = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)].homepage;
                            if (!url.empty()) ShellExecuteW(hwnd, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        }
                        return 0;
                    }
                    case IDC_BTN_OPEN_CUSTOM_CFG: {
                        if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
                            const auto& mod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
                            InvokeModCustomWindow(mod, hwnd, g_app.modsDir);
                            ModEntry& mutMod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
                            if (mutMod.hasGetInfo) QueryModInfo(mutMod, g_app.modsDir);
                            CrossReferenceManifest();
                            UpdateRightPaneForSelection();
                        }
                        return 0;
                    }
                    case IDC_BTN_OPEN_INI: {
                        if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
                            const auto& ini = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)].iniPath;
                            if (!ini.empty()) ShellExecuteW(hwnd, L"open", ini.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        }
                        return 0;
                    }
                    case IDC_BTN_UPDATE_INSTALLED: {
                        if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
                            const auto& m = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
                            if (m.manifestIndex >= 0 && m.manifestIndex < static_cast<int>(g_app.manifest.mods.size())) {
                                const auto& e = g_app.manifest.mods[static_cast<size_t>(m.manifestIndex)];
                                StartDownload(e.downloadUrl, e.fileName, e.name, e.sha256);
                            }
                        }
                        return 0;
                    }
                    case IDC_BTN_SAVE_CFG:
                        HandleSaveCurrentConfig();
                        return 0;
                    case IDC_BTN_RESET_CFG:
                        HandleResetCurrentConfig();
                        return 0;
                    case IDC_CAT_REFRESH:
                        RefreshManifestAsync(true);
                        return 0;
                    case IDC_CAT_DIRECT_URL:
                        OpenDirectUrlDownloadDialog();
                        return 0;
                    case IDC_CAT_OPEN_MANIFEST:
                        if (FileExists(g_app.localManifestPath)) {
                            ShellExecuteW(hwnd, L"open", g_app.localManifestPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        } else {
                            MessageBoxW(hwnd, (L"ファイルが見つかりません:\n" + g_app.localManifestPath).c_str(),
                                L"EducationDLL", MB_OK | MB_ICONWARNING);
                        }
                        return 0;
                    case IDC_CAT_BTN_DOWNLOAD:
                        if (g_app.selectedCatalogIndex >= 0 &&
                            g_app.selectedCatalogIndex < static_cast<int>(g_app.manifest.mods.size())) {
                            const auto& e = g_app.manifest.mods[static_cast<size_t>(g_app.selectedCatalogIndex)];
                            StartDownload(e.downloadUrl, e.fileName, e.name, e.sha256);
                        }
                        return 0;
                    case IDC_CAT_BTN_HOMEPAGE:
                        if (g_app.selectedCatalogIndex >= 0 &&
                            g_app.selectedCatalogIndex < static_cast<int>(g_app.manifest.mods.size())) {
                            const auto& url = g_app.manifest.mods[static_cast<size_t>(g_app.selectedCatalogIndex)].homepage;
                            if (!url.empty()) ShellExecuteW(hwnd, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        }
                        return 0;
                    case IDC_CAT_BTN_SHOW_LOCAL:
                        if (g_app.selectedCatalogIndex >= 0 &&
                            g_app.selectedCatalogIndex < static_cast<int>(g_app.manifest.mods.size())) {
                            const auto& e = g_app.manifest.mods[static_cast<size_t>(g_app.selectedCatalogIndex)];
                            g_app.activeTab = ActiveTab::Installed;
                            LayoutMainWindow();
                            PopulateModListView(e.fileName);
                        }
                        return 0;
                    case IDC_CAT_BTN_CANCEL_DL:
                        g_app.cancelDownload.store(true);
                        EnableWindow(g_app.hwndCatBtnCancelDl, FALSE);
                        SetWindowTextW(g_app.hwndCatProgressLabel, L"キャンセル中...");
                        return 0;
                }
            }
            break;
        }
        case WM_MOUSEWHEEL: {
            if (g_app.activeTab == ActiveTab::Installed && g_app.hwndScrollPanel) {
                POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
                RECT rc{};
                GetWindowRect(g_app.hwndScrollPanel, &rc);
                if (PtInRect(&rc, pt)) {
                    SendMessageW(g_app.hwndScrollPanel, WM_MOUSEWHEEL, wParam, lParam);
                    return 0;
                }
            }
            break;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, g_theme.textPrimary);
            SetBkColor(hdc, g_theme.controlBg);
            return reinterpret_cast<LRESULT>(g_app.hBrControl);
        }
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, g_theme.textPrimary);
            return reinterpret_cast<LRESULT>(g_app.hBrBg);
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND hCtrl = reinterpret_cast<HWND>(lParam);
            SetBkMode(hdc, TRANSPARENT);
            if (hCtrl == g_app.hwndCfgStatus) {
                SetTextColor(hdc, g_app.configDirty ? g_theme.amber : g_theme.greenFg);
                return reinterpret_cast<LRESULT>(g_app.hBrCard);
            }
            if (hCtrl == g_app.hwndManifestSrcLabel) {
                SetTextColor(hdc, g_theme.textMuted);
                return reinterpret_cast<LRESULT>(g_app.hBrToolbar);
            }
            if (hCtrl == g_app.hwndCatProgressLabel) {
                SetTextColor(hdc, g_theme.textBody);
                return reinterpret_cast<LRESULT>(g_app.hBrCard);
            }
            SetTextColor(hdc, g_theme.textBody);
            return reinterpret_cast<LRESULT>(g_app.hBrBg);
        }
        case WM_SETTINGCHANGE: {
            if (g_app.themeMode == ThemeMode::System && lParam &&
                _wcsicmp(reinterpret_cast<const wchar_t*>(lParam), L"ImmersiveColorSet") == 0) {
                ApplyThemeToApp();
            }
            return 0;
        }
        case WM_PAINT:
            PaintMainWindow(hwnd);
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = g_app.S(900);
            mmi->ptMinTrackSize.y = g_app.S(540);
            return 0;
        }
        case WM_CLOSE:
            if (!ConfirmDiscardDirtyChanges()) {
                return 0;
            }
            if (g_app.downloading.load()) {
                int res = MessageBoxW(hwnd, L"ダウンロードが実行中です。中断して終了しますか？",
                    L"EducationDLL", MB_YESNO | MB_ICONQUESTION);
                if (res != IDYES) return 0;
                g_app.cancelDownload.store(true);
            }
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            g_app.shuttingDown.store(true);
            g_app.cancelDownload.store(true);
            if (g_app.downloadThread.joinable()) g_app.downloadThread.join();
            if (g_app.manifestThread.joinable()) g_app.manifestThread.join();
            if (g_app.selfUpdateThread.joinable()) g_app.selfUpdateThread.join();
            ClearDynamicConfigControls();
            g_app.currentIcon.reset();
            if (g_app.hFontNormal) DeleteObject(g_app.hFontNormal);
            if (g_app.hFontBold) DeleteObject(g_app.hFontBold);
            if (g_app.hFontTitle) DeleteObject(g_app.hFontTitle);
            if (g_app.hFontSmall) DeleteObject(g_app.hFontSmall);
            if (g_app.hFontBrand) DeleteObject(g_app.hFontBrand);
            if (g_app.hBrBg) DeleteObject(g_app.hBrBg);
            if (g_app.hBrCard) DeleteObject(g_app.hBrCard);
            if (g_app.hBrToolbar) DeleteObject(g_app.hBrToolbar);
            if (g_app.hBrControl) DeleteObject(g_app.hBrControl);
            if (g_app.hBrList) DeleteObject(g_app.hBrList);
            if (g_app.hBrInfoNote) DeleteObject(g_app.hBrInfoNote);
            if (g_app.hBrInfoTip) DeleteObject(g_app.hBrInfoTip);
            if (g_app.hBrInfoWarn) DeleteObject(g_app.hBrInfoWarn);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// Non-GUI Verification Modes
// ============================================================================

int RunVerifyApiMode(const std::wstring& modsDir, const std::wstring& outPath) {
    auto mods = ScanMods(modsDir);
    std::ostringstream oss;
    oss << "EducationDLL option.exe ModMenu API Verification\n";
    oss << "modsDir: " << WideToUtf8(modsDir) << "\n";
    oss << "totalMods: " << mods.size() << "\n\n";
    for (const auto& m : mods) {
        oss << "- file: " << WideToUtf8(m.fileName)
            << " | enabled=" << (m.enabled ? "true" : "false")
            << " | api=" << (m.SupportsApi() ? "true" : "false")
            << " | name=" << WideToUtf8(m.name)
            << " | version=" << WideToUtf8(m.version)
            << " | author=" << WideToUtf8(m.author) << "\n";
        if (!m.probeError.empty()) {
            oss << "  probeError=" << WideToUtf8(m.probeError) << "\n";
        }
        if (m.HasDeclarativeConfig()) {
            std::vector<ConfigItem> items;
            bool ok = LoadModConfigSchema(m, items);
            oss << "  configSchemaOk=" << (ok ? "true" : "false")
                << " | itemCount=" << items.size() << "\n";
        }
    }
    if (!outPath.empty()) {
        std::ofstream f(outPath, std::ios::binary | std::ios::trunc);
        if (f) f << oss.str();
    }
    return 0;
}

int RunVerifyManifestMode(const std::wstring& manifestPath, const std::wstring& outPath) {
    edudll::ModManifest m;
    std::wstring err;
    bool ok = edudll::LoadManifestFromFile(manifestPath, m, err);
    std::ostringstream oss;
    oss << "EducationDLL option.exe Manifest Verification\n";
    oss << "path: " << WideToUtf8(manifestPath) << "\n";
    oss << "ok: " << (ok ? "true" : "false") << "\n";
    if (!ok) {
        oss << "error: " << WideToUtf8(err) << "\n";
    } else {
        oss << "catalogName: " << WideToUtf8(m.name) << "\n";
        oss << "updatedAt: " << WideToUtf8(m.updatedAt) << "\n";
        oss << "modCount: " << m.mods.size() << "\n\n";
        for (const auto& e : m.mods) {
            oss << "- id=" << WideToUtf8(e.id)
                << " | name=" << WideToUtf8(e.name)
                << " | ver=" << WideToUtf8(e.version)
                << " | cat=" << WideToUtf8(e.category)
                << " | file=" << WideToUtf8(e.fileName)
                << " | url=" << WideToUtf8(e.downloadUrl) << "\n";
        }
    }
    if (!outPath.empty()) {
        std::ofstream f(outPath, std::ios::binary | std::ios::trunc);
        if (f) f << oss.str();
    }
    return ok ? 0 : 1;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int nCmdShow) {
    SetEnvironmentVariableW(EDUMOD_OPTION_HOST_ENV, L"1");

    g_app.hInst = hInstance;
    g_app.exeDir = GetExeDir();
    g_app.modsDir = g_app.exeDir + L"\\mods";
    g_app.iniPath = g_app.exeDir + L"\\config.ini";
    g_app.localManifestPath = g_app.exeDir + L"\\" + kLocalManifestName;

    if (!DirectoryExists(g_app.modsDir)) {
        CreateDirectoryW(g_app.modsDir.c_str(), nullptr);
    }

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (wcscmp(argv[i], L"--worker-probe") == 0 && i + 3 < argc) {
                std::wstring dll = argv[i + 1];
                std::wstring mdir = argv[i + 2];
                std::wstring out = argv[i + 3];
                LocalFree(argv);
                return RunWorkerProbeMode(dll, mdir, out);
            }
            if (wcscmp(argv[i], L"--worker-save") == 0 && i + 3 < argc) {
                std::wstring dll = argv[i + 1];
                std::wstring inF = argv[i + 2];
                std::wstring outF = argv[i + 3];
                LocalFree(argv);
                return RunWorkerSaveMode(dll, inF, outF);
            }
            if (wcscmp(argv[i], L"--worker-reset") == 0 && i + 2 < argc) {
                std::wstring dll = argv[i + 1];
                std::wstring outF = argv[i + 2];
                LocalFree(argv);
                return RunWorkerResetMode(dll, outF);
            }
            if (wcscmp(argv[i], L"--apply-update") == 0 && i + 3 < argc) {
                DWORD pid = static_cast<DWORD>(wcstoul(argv[i + 1], nullptr, 10));
                std::wstring zip = argv[i + 2];
                std::wstring instDir = argv[i + 3];
                LocalFree(argv);
                return edudll::RunSelfUpdateApplier(pid, zip, instDir);
            }
            if (wcscmp(argv[i], L"--updated") == 0) {
                g_app.launchedAfterUpdate = true;
            }
            if (wcscmp(argv[i], L"--verify-api") == 0) {
                std::wstring outFile = (i + 1 < argc) ? argv[i + 1] : L"";
                LocalFree(argv);
                return RunVerifyApiMode(g_app.modsDir, outFile);
            }
            if (wcscmp(argv[i], L"--verify-manifest") == 0) {
                std::wstring outFile = (i + 1 < argc) ? argv[i + 1] : L"";
                LocalFree(argv);
                return RunVerifyManifestMode(g_app.localManifestPath, outFile);
            }
        }
        LocalFree(argv);
    }

    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_UPDOWN_CLASS | ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    Gdiplus::GdiplusStartupInput gdiInput;
    ULONG_PTR gdiToken = 0;
    Gdiplus::GdiplusStartup(&gdiToken, &gdiInput, nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kMainWndClass;
    RegisterClassExW(&wc);

    WNDCLASSEXW wcScroll{};
    wcScroll.cbSize = sizeof(wcScroll);
    wcScroll.style = CS_HREDRAW | CS_VREDRAW;
    wcScroll.lpfnWndProc = ScrollPanelProc;
    wcScroll.hInstance = hInstance;
    wcScroll.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wcScroll.lpszClassName = kScrollPanelClass;
    RegisterClassExW(&wcScroll);

    WNDCLASSEXW wcDlg{};
    wcDlg.cbSize = sizeof(wcDlg);
    wcDlg.lpfnWndProc = LauncherDlgProc;
    wcDlg.hInstance = hInstance;
    wcDlg.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wcDlg.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wcDlg.lpszClassName = kLauncherDlgClass;
    RegisterClassExW(&wcDlg);

    WNDCLASSEXW wcUrl{};
    wcUrl.cbSize = sizeof(wcUrl);
    wcUrl.lpfnWndProc = DirectUrlDlgProc;
    wcUrl.hInstance = hInstance;
    wcUrl.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wcUrl.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wcUrl.lpszClassName = kDirectUrlDlgClass;
    RegisterClassExW(&wcUrl);

    int initW = 1080;
    int initH = 700;
    int scrW = GetSystemMetrics(SM_CXSCREEN);
    int scrH = GetSystemMetrics(SM_CYSCREEN);
    int initX = std::max(0, (scrW - initW) / 2);
    int initY = std::max(0, (scrH - initH) / 2);

    HWND hwnd = CreateWindowExW(
        0,
        kMainWndClass,
        L"EducationDLL - Mod Menu & オプション",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        initX, initY, initW, initH,
        nullptr, nullptr, hInstance, nullptr);

    if (!hwnd) {
        Gdiplus::GdiplusShutdown(gdiToken);
        if (SUCCEEDED(hrCom)) CoUninitialize();
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        // Keybind capture mode intercepts the next key press
        if (g_listeningKeybindIndex >= 0 &&
            (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN)) {
            int vk = static_cast<int>(msg.wParam);
            if (g_listeningKeybindIndex < static_cast<int>(g_app.dynamicBindings.size())) {
                auto& b = g_app.dynamicBindings[static_cast<size_t>(g_listeningKeybindIndex)];
                if (vk != VK_ESCAPE) {
                    b.vkCode = vk;
                    MarkConfigDirty(true);
                }
                SetWindowTextW(b.hwndMain, FormatVkKeyName(b.vkCode).c_str());
            }
            g_listeningKeybindIndex = -1;
            continue;
        }
        // Global keyboard shortcuts
        if (msg.message == WM_KEYDOWN) {
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (ctrl && msg.wParam == 'S' && g_app.activeTab == ActiveTab::Installed) {
                HandleSaveCurrentConfig();
                continue;
            }
            if (ctrl && msg.wParam == 'F') {
                HWND target = (g_app.activeTab == ActiveTab::Installed) ? g_app.hwndSearch : g_app.hwndCatSearch;
                if (target) SetFocus(target);
                continue;
            }
            if (msg.wParam == VK_F5) {
                if (g_app.activeTab == ActiveTab::Installed) {
                    RefreshMods();
                    SetStatus(L"Mod 一覧を再読み込みしました。");
                } else {
                    RefreshManifestAsync(true);
                }
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(gdiToken);
    if (SUCCEEDED(hrCom)) CoUninitialize();
    return static_cast<int>(msg.wParam);
}
