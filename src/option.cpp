#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <uxtheme.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "edu_mod_api.h"

namespace {

constexpr const wchar_t* kMainWndClass = L"EduDllOptionMainWnd";
constexpr const wchar_t* kScrollPanelClass = L"EduDllOptionScrollPanel";
constexpr const wchar_t* kLauncherDlgClass = L"EduDllOptionLauncherDlg";
constexpr const wchar_t* kDefaultUwpAumid =
    L"Microsoft.MinecraftEducationEdition_8wekyb3d8bbwe!Microsoft.MinecraftEducationEdition";
constexpr const wchar_t* kDisabledSuffix = L".disabled";

// Control IDs
enum ControlId : int {
    IDC_SEARCH_EDIT = 1001,
    IDC_BTN_ADD_MOD = 1002,
    IDC_BTN_OPEN_MODS = 1003,
    IDC_BTN_REFRESH = 1004,
    IDC_BTN_LAUNCHER_CFG = 1005,
    IDC_BTN_LAUNCH_MC = 1006,
    IDC_MOD_LIST = 1007,
    IDC_LEFT_HEADER = 1008,

    IDC_BTN_TOGGLE_MOD = 1010,
    IDC_BTN_DELETE_MOD = 1011,
    IDC_BTN_HOMEPAGE = 1012,
    IDC_BTN_OPEN_CUSTOM_CFG = 1013,
    IDC_BTN_OPEN_INI = 1014,

    IDC_BTN_SAVE_CFG = 1020,
    IDC_BTN_RESET_CFG = 1021,
    IDC_STATUS_LABEL = 1022,
    IDC_CFG_STATUS_LABEL = 1023,

    // Dynamic config controls start at 2000
    IDC_DYNAMIC_BASE = 2000,
    // Dynamic browse / action buttons start at 4000
    IDC_DYNAMIC_BTN_BASE = 4000,

    // Launcher settings dialog
    IDC_DLG_AUMID_EDIT = 5001,
    IDC_DLG_AUMID_DEFAULT = 5002,
    IDC_DLG_OK = 5003,
    IDC_DLG_CANCEL = 5004,
};

enum class ConfigItemType {
    Category,
    Bool,
    Int,
    Float,
    String,
    Choice,
    FilePath,
    Button,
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
    std::vector<std::wstring> choices;
    int choiceIndex = 0;
    std::wstring fileFilter;
    bool isFolder = false;
    std::wstring buttonText;
};

struct ModEntry {
    std::wstring filePath;     // Full path to .dll or .dll.disabled
    std::wstring fileName;     // File name (e.g. AppCustomizer.dll or AppCustomizer.dll.disabled)
    std::wstring baseDllName;  // Without .disabled (e.g. AppCustomizer.dll)
    std::wstring stemName;     // Without .dll (e.g. AppCustomizer)
    bool enabled = true;

    // Detected exports (probed safely without executing DllMain)
    bool hasGetInfo = false;
    bool hasRegisterConfig = false;
    bool hasSaveConfig = false;
    bool hasOnAction = false;
    bool hasResetConfig = false;
    bool hasOpenConfigWindow = false;
    bool hasInitHooks = false;

    // Metadata from EduMod_GetInfo (or fallback)
    bool hasApiInfo = false;
    std::wstring id;
    std::wstring name;
    std::wstring version;
    std::wstring author;
    std::wstring description;
    std::wstring homepage;
    std::wstring iconPath; // Resolved absolute path if exists
    uint32_t flags = 0;

    // Optional matching .ini path
    std::wstring iniPath;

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
    HWND hwndMain = nullptr;
    HWND hwndAux = nullptr; // Browse button or UpDown or Action button
    int mainCtrlId = 0;
    int auxCtrlId = 0;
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

// Convert pipe-delimited filter "Images|*.png;*.jpg|All|*.*" to Win32 double-null filter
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

struct ValueStore {
    std::map<std::wstring, bool> bools;
    std::map<std::wstring, int> ints;
    std::map<std::wstring, double> floats;
    std::map<std::wstring, std::wstring> strings;
    std::map<std::wstring, int> choices;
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

// ============================================================================
// Safe Mod Discovery & Short-Lived DLL Invocation
// ============================================================================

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
    if (!mod.hasGetInfo) return;

    HMODULE hMod = LoadLibraryW(mod.filePath.c_str());
    if (!hMod) return;

    auto getInfo = reinterpret_cast<EduMod_GetInfoFn>(GetProcAddress(hMod, EDUMOD_SYM_GET_INFO));
    if (getInfo) {
        EduModInfo info{};
        info.structSize = sizeof(EduModInfo);
        info.apiVersion = EDUMOD_API_VERSION;
        if (getInfo(&info) != 0) {
            mod.hasApiInfo = true;
            if (info.id[0]) mod.id = info.id;
            if (info.name[0]) mod.name = info.name;
            if (info.version[0]) mod.version = info.version;
            if (info.author[0]) mod.author = info.author;
            if (info.description[0]) mod.description = info.description;
            if (info.homepage[0]) mod.homepage = info.homepage;
            mod.flags = info.flags;
            if (info.iconPath[0]) {
                std::wstring raw = info.iconPath;
                std::wstring candidate = IsAbsolutePath(raw) ? raw : (modsDir + L"\\" + raw);
                if (FileExists(candidate)) {
                    mod.iconPath = candidate;
                }
            }
        }
    }

    FreeLibrary(hMod);
}

bool LoadModConfigSchema(const ModEntry& mod, std::vector<ConfigItem>& outItems) {
    outItems.clear();
    if (!mod.hasRegisterConfig) return false;

    HMODULE hMod = LoadLibraryW(mod.filePath.c_str());
    if (!hMod) return false;

    bool ok = false;
    auto regFn = reinterpret_cast<EduMod_RegisterConfigFn>(GetProcAddress(hMod, EDUMOD_SYM_REGISTER_CONFIG));
    if (regFn) {
        ConfigCollector collector;
        EduModConfigHost host{};
        host.structSize = sizeof(EduModConfigHost);
        host.apiVersion = EDUMOD_API_VERSION;
        host.addCategory = Host_AddCategory;
        host.addBool = Host_AddBool;
        host.addInt = Host_AddInt;
        host.addFloat = Host_AddFloat;
        host.addString = Host_AddString;
        host.addChoice = Host_AddChoice;
        host.addFilePath = Host_AddFilePath;
        host.addButton = Host_AddButton;

        if (regFn(&host, &collector) != 0) {
            outItems = std::move(collector.items);
            ok = true;
        }
    }

    FreeLibrary(hMod);
    return ok;
}

bool SaveModConfigValues(const ModEntry& mod, ValueStore& store, std::wstring& outErr) {
    if (!mod.hasSaveConfig) {
        outErr = L"この Mod は設定の保存 (EduMod_SaveConfig) に対応していません。";
        return false;
    }

    HMODULE hMod = LoadLibraryW(mod.filePath.c_str());
    if (!hMod) {
        outErr = L"DLL の読み込みに失敗しました (error=" + std::to_wstring(GetLastError()) + L")";
        return false;
    }

    bool ok = false;
    auto saveFn = reinterpret_cast<EduMod_SaveConfigFn>(GetProcAddress(hMod, EDUMOD_SYM_SAVE_CONFIG));
    if (saveFn) {
        EduModConfigValues values{};
        values.structSize = sizeof(EduModConfigValues);
        values.apiVersion = EDUMOD_API_VERSION;
        values.ctx = &store;
        values.getBool = Values_GetBool;
        values.getInt = Values_GetInt;
        values.getFloat = Values_GetFloat;
        values.getString = Values_GetString;
        values.getChoice = Values_GetChoice;

        wchar_t errBuf[512]{};
        ok = (saveFn(&values, errBuf, static_cast<int>(_countof(errBuf))) != 0);
        if (!ok) {
            outErr = errBuf[0] ? std::wstring(errBuf) : L"設定の保存に失敗しました。";
        }
    } else {
        outErr = L"EduMod_SaveConfig が見つかりませんでした。";
    }

    FreeLibrary(hMod);
    return ok;
}

bool InvokeModAction(const ModEntry& mod, const std::wstring& actionKey, HWND parentHwnd, std::wstring& outMsg) {
    if (!mod.hasOnAction) return false;

    HMODULE hMod = LoadLibraryW(mod.filePath.c_str());
    if (!hMod) return false;

    bool ok = false;
    auto actFn = reinterpret_cast<EduMod_OnActionFn>(GetProcAddress(hMod, EDUMOD_SYM_ON_ACTION));
    if (actFn) {
        wchar_t msgBuf[512]{};
        ok = (actFn(actionKey.c_str(), parentHwnd, msgBuf, static_cast<int>(_countof(msgBuf))) != 0);
        if (msgBuf[0]) outMsg = msgBuf;
    }

    FreeLibrary(hMod);
    return ok;
}

bool InvokeModReset(const ModEntry& mod, std::wstring& outErr) {
    if (!mod.hasResetConfig) return false;

    HMODULE hMod = LoadLibraryW(mod.filePath.c_str());
    if (!hMod) return false;

    bool ok = false;
    auto resetFn = reinterpret_cast<EduMod_ResetConfigFn>(GetProcAddress(hMod, EDUMOD_SYM_RESET_CONFIG));
    if (resetFn) {
        wchar_t errBuf[512]{};
        ok = (resetFn(errBuf, static_cast<int>(_countof(errBuf))) != 0);
        if (!ok && errBuf[0]) outErr = errBuf;
    }

    FreeLibrary(hMod);
    return ok;
}

bool InvokeModCustomWindow(const ModEntry& mod, HWND parentHwnd, const std::wstring& modsDir) {
    if (!mod.hasOpenConfigWindow) return false;

    HMODULE hMod = LoadLibraryW(mod.filePath.c_str());
    if (!hMod) return false;

    bool ok = false;
    auto openFn = reinterpret_cast<EduMod_OpenConfigWindowFn>(GetProcAddress(hMod, EDUMOD_SYM_OPEN_CONFIG_WINDOW));
    if (openFn) {
        ok = (openFn(parentHwnd, modsDir.c_str()) != 0);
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
        m.stemName = m.baseDllName.substr(0, m.baseDllName.size() - 4); // strip ".dll"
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
        if (m.hasGetInfo) {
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

// ============================================================================
// Folder Picker (Modern IFileDialog)
// ============================================================================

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

// ============================================================================
// Application State & GUI
// ============================================================================

struct AppState {
    HINSTANCE hInst = nullptr;
    HWND hwndMain = nullptr;
    UINT dpi = 96;

    std::wstring exeDir;
    std::wstring modsDir;
    std::wstring iniPath;

    // Fonts & Brushes
    HFONT hFontNormal = nullptr;
    HFONT hFontBold = nullptr;
    HFONT hFontTitle = nullptr;
    HFONT hFontSmall = nullptr;
    HBRUSH hBrBg = nullptr;
    HBRUSH hBrCard = nullptr;
    HBRUSH hBrToolbar = nullptr;

    // Top toolbar controls
    HWND hwndSearch = nullptr;
    HWND hwndBtnAdd = nullptr;
    HWND hwndBtnOpenMods = nullptr;
    HWND hwndBtnRefresh = nullptr;
    HWND hwndBtnLauncherCfg = nullptr;
    HWND hwndBtnLaunchMc = nullptr;

    // Left pane
    HWND hwndLeftHeader = nullptr;
    HWND hwndModList = nullptr;

    // Right pane info header buttons
    HWND hwndBtnToggle = nullptr;
    HWND hwndBtnDelete = nullptr;
    HWND hwndBtnHomepage = nullptr;
    HWND hwndBtnCustomCfg = nullptr;
    HWND hwndBtnOpenIni = nullptr;

    // Right pane scrollable config panel & bottom bar
    HWND hwndScrollPanel = nullptr;
    HWND hwndBtnSave = nullptr;
    HWND hwndBtnReset = nullptr;
    HWND hwndCfgStatus = nullptr;

    // Bottom status bar
    HWND hwndStatusLabel = nullptr;

    // Data
    std::vector<ModEntry> allMods;
    std::vector<size_t> filteredIndices;
    int selectedModIndex = -1; // Index into allMods
    bool updatingList = false;

    // Currently displayed mod icon & config
    std::unique_ptr<Gdiplus::Image> currentIcon;
    std::vector<ConfigItem> currentConfigItems;
    std::vector<DynamicControlBinding> dynamicBindings;
    std::vector<HWND> dynamicAllControls;
    int scrollY = 0;
    int scrollContentHeight = 0;

    // Cached right-pane header rect for painting
    RECT rcRightHeader{};
    RECT rcRightPanel{};
    RECT rcBottomSaveBar{};

    int S(int px) const {
        return MulDiv(px, static_cast<int>(dpi), 96);
    }

    void RecreateFonts() {
        auto del = [](HFONT& f) {
            if (f) { DeleteObject(f); f = nullptr; }
        };
        del(hFontNormal);
        del(hFontBold);
        del(hFontTitle);
        del(hFontSmall);

        const wchar_t* face = L"Yu Gothic UI";
        hFontNormal = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, face);
        hFontBold = CreateFontW(-S(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, face);
        hFontTitle = CreateFontW(-S(19), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, face);
        hFontSmall = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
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

void SetCfgStatus(const std::wstring& msg) {
    if (g_app.hwndCfgStatus) {
        SetWindowTextW(g_app.hwndCfgStatus, msg.c_str());
    }
}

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
    ClearDynamicConfigControls();
    if (!g_app.hwndScrollPanel) return;

    RECT rc{};
    GetClientRect(g_app.hwndScrollPanel, &rc);
    int panelW = std::max(g_app.S(260), static_cast<int>(rc.right - rc.left) - g_app.S(24));
    int padX = g_app.S(16);
    int y = g_app.S(12);
    int ctrlW = panelW - padX * 2;

    auto addCtrl = [&](HWND h, HFONT font = nullptr) {
        if (h) {
            SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : g_app.hFontNormal), TRUE);
            g_app.dynamicAllControls.push_back(h);
        }
        return h;
    };

    if (g_app.selectedModIndex < 0 || g_app.selectedModIndex >= static_cast<int>(g_app.allMods.size())) {
        HWND hMsg = addCtrl(CreateWindowExW(0, L"STATIC",
            L"左の一覧から Mod を選択すると、詳細情報と設定が表示されます。\n\n"
            L"ヒント: 「+ Mod を追加」ボタンまたは .dll ファイルのドラッグ＆ドロップで Mod を導入できます。",
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            padX, y + g_app.S(20), ctrlW, g_app.S(80),
            g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
        (void)hMsg;
        g_app.scrollContentHeight = y + g_app.S(120);
        UpdateScrollBar();
        return;
    }

    const ModEntry& mod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];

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
        addCtrl(CreateWindowExW(0, L"STATIC", msg.c_str(),
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            padX, y + g_app.S(12), ctrlW, g_app.S(120),
            g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
        g_app.scrollContentHeight = y + g_app.S(140);
        UpdateScrollBar();
        return;
    }

    if (g_app.currentConfigItems.empty()) {
        addCtrl(CreateWindowExW(0, L"STATIC", L"この Mod には設定項目がありません。",
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            padX, y + g_app.S(12), ctrlW, g_app.S(30),
            g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
        g_app.scrollContentHeight = y + g_app.S(60);
        UpdateScrollBar();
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
            if (i > 0) y += g_app.S(10);
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(22),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontBold);
            y += g_app.S(23);
            addCtrl(CreateWindowExW(0, L"STATIC", L"",
                WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
                padX, y, ctrlW, g_app.S(2),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
            y += g_app.S(10);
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
            y += g_app.S(25);
        } else if (item.type == ConfigItemType::Int) {
            std::wstring lbl = item.label + L" (" + std::to_wstring(item.intMin) + L" 〜 " + std::to_wstring(item.intMax) + L")";
            addCtrl(CreateWindowExW(0, L"STATIC", lbl.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
            y += g_app.S(22);

            binding.mainCtrlId = nextCtrlId++;
            int editW = std::min(ctrlW, g_app.S(160));
            binding.hwndMain = addCtrl(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", std::to_wstring(item.intVal).c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                padX, y, editW, g_app.S(26),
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
            y += g_app.S(30);
        } else if (item.type == ConfigItemType::Float) {
            wchar_t rangeBuf[128]{};
            std::swprintf(rangeBuf, _countof(rangeBuf), L" (%.2f 〜 %.2f)", item.floatMin, item.floatMax);
            std::wstring lbl = item.label + rangeBuf;
            addCtrl(CreateWindowExW(0, L"STATIC", lbl.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
            y += g_app.S(22);

            wchar_t valBuf[64]{};
            std::swprintf(valBuf, _countof(valBuf), L"%.4g", item.floatVal);
            binding.mainCtrlId = nextCtrlId++;
            int editW = std::min(ctrlW, g_app.S(160));
            binding.hwndMain = addCtrl(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", valBuf,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                padX, y, editW, g_app.S(26),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            y += g_app.S(30);
        } else if (item.type == ConfigItemType::String) {
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
            y += g_app.S(22);

            binding.mainCtrlId = nextCtrlId++;
            binding.hwndMain = addCtrl(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", item.strVal.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                padX, y, ctrlW, g_app.S(26),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            SendMessageW(binding.hwndMain, EM_SETLIMITTEXT, static_cast<WPARAM>(item.maxLen), 0);
            y += g_app.S(30);
        } else if (item.type == ConfigItemType::Choice) {
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
            y += g_app.S(22);

            binding.mainCtrlId = nextCtrlId++;
            int comboW = std::min(ctrlW, g_app.S(300));
            binding.hwndMain = addCtrl(CreateWindowExW(0, L"COMBOBOX", nullptr,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                padX, y, comboW, g_app.S(200),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));
            for (const auto& opt : item.choices) {
                SendMessageW(binding.hwndMain, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(opt.c_str()));
            }
            if (!item.choices.empty()) {
                int sel = std::max(0, std::min(item.choiceIndex, static_cast<int>(item.choices.size()) - 1));
                SendMessageW(binding.hwndMain, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
            }
            y += g_app.S(30);
        } else if (item.type == ConfigItemType::FilePath) {
            addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX, y, ctrlW, g_app.S(20),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
            y += g_app.S(22);

            int btnW = g_app.S(82);
            int gap = g_app.S(8);
            int editW = std::max(g_app.S(100), ctrlW - btnW - gap);

            binding.mainCtrlId = nextCtrlId++;
            binding.hwndMain = addCtrl(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", item.strVal.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                padX, y, editW, g_app.S(26),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.mainCtrlId)),
                g_app.hInst, nullptr));

            binding.auxCtrlId = nextBtnId++;
            binding.hwndAux = addCtrl(CreateWindowExW(0, L"BUTTON", L"参照...",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                padX + editW + gap, y, btnW, g_app.S(26),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.auxCtrlId)),
                g_app.hInst, nullptr));
            y += g_app.S(30);
        } else if (item.type == ConfigItemType::Button) {
            if (!item.label.empty()) {
                addCtrl(CreateWindowExW(0, L"STATIC", item.label.c_str(),
                    WS_CHILD | WS_VISIBLE | SS_LEFT,
                    padX, y, ctrlW, g_app.S(20),
                    g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr));
                y += g_app.S(22);
            }
            binding.auxCtrlId = nextBtnId++;
            binding.hwndAux = addCtrl(CreateWindowExW(0, L"BUTTON", item.buttonText.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                padX, y, std::min(ctrlW, g_app.S(220)), g_app.S(28),
                g_app.hwndScrollPanel, reinterpret_cast<HMENU>(static_cast<INT_PTR>(binding.auxCtrlId)),
                g_app.hInst, nullptr));
            y += g_app.S(32);
        }

        if (!item.description.empty()) {
            addCtrl(CreateWindowExW(0, L"STATIC", item.description.c_str(),
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                padX + g_app.S(2), y, ctrlW - g_app.S(4), g_app.S(30),
                g_app.hwndScrollPanel, nullptr, g_app.hInst, nullptr), g_app.hFontSmall);
            y += g_app.S(32);
        } else {
            y += g_app.S(6);
        }

        g_app.dynamicBindings.push_back(binding);
    }

    g_app.scrollContentHeight = y + g_app.S(16);
    UpdateScrollBar();
}

void UpdateRightPaneForSelection() {
    g_app.currentIcon.reset();
    g_app.currentConfigItems.clear();
    SetCfgStatus(L"");

    bool hasSel = (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size()));
    if (!hasSel) {
        ShowWindow(g_app.hwndBtnToggle, SW_HIDE);
        ShowWindow(g_app.hwndBtnDelete, SW_HIDE);
        ShowWindow(g_app.hwndBtnHomepage, SW_HIDE);
        ShowWindow(g_app.hwndBtnCustomCfg, SW_HIDE);
        ShowWindow(g_app.hwndBtnOpenIni, SW_HIDE);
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
    ShowWindow(g_app.hwndBtnToggle, SW_SHOW);
    ShowWindow(g_app.hwndBtnDelete, SW_SHOW);
    ShowWindow(g_app.hwndBtnHomepage, mod.homepage.empty() ? SW_HIDE : SW_SHOW);
    ShowWindow(g_app.hwndBtnCustomCfg, mod.HasCustomDialog() ? SW_SHOW : SW_HIDE);
    ShowWindow(g_app.hwndBtnOpenIni, mod.iniPath.empty() ? SW_HIDE : SW_SHOW);

    if (mod.HasDeclarativeConfig()) {
        LoadModConfigSchema(mod, g_app.currentConfigItems);
    }

    EnableWindow(g_app.hwndBtnSave, (mod.HasDeclarativeConfig() && mod.hasSaveConfig) ? TRUE : FALSE);
    EnableWindow(g_app.hwndBtnReset, mod.hasResetConfig ? TRUE : FALSE);

    BuildDynamicConfigControls();
    InvalidateRect(g_app.hwndMain, &g_app.rcRightHeader, TRUE);
}

void PopulateModListView(const std::wstring& preserveBaseDllName = L"") {
    g_app.updatingList = true;
    ListView_DeleteAllItems(g_app.hwndModList);
    g_app.filteredIndices.clear();

    std::wstring query = ToLower(WideTrim(GetControlText(g_app.hwndSearch)));
    int enabledCount = 0;
    for (const auto& m : g_app.allMods) {
        if (m.enabled) ++enabledCount;
    }

    std::wstring headerText = L"インストール済み Mod (" + std::to_wstring(enabledCount) +
                              L" / " + std::to_wstring(g_app.allMods.size()) + L" 有効)";
    SetWindowTextW(g_app.hwndLeftHeader, headerText.c_str());

    int selectRow = -1;
    for (size_t i = 0; i < g_app.allMods.size(); ++i) {
        const ModEntry& m = g_app.allMods[i];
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
}

void RefreshMods(const std::wstring& preserveBaseDllName = L"") {
    std::wstring keep = preserveBaseDllName;
    if (keep.empty() && g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
        keep = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)].baseDllName;
    }
    g_app.allMods = ScanMods(g_app.modsDir);
    PopulateModListView(keep);
}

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
    RefreshMods();
    SetStatus(removedName + L" を削除しました。");
}

void HandleSaveCurrentConfig() {
    if (g_app.selectedModIndex < 0 || g_app.selectedModIndex >= static_cast<int>(g_app.allMods.size())) return;
    const ModEntry& mod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];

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
            case ConfigItemType::FilePath: {
                store.strings[item.key] = GetControlText(b.hwndMain);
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
        SetCfgStatus(L"設定を保存しました。");
        SetStatus(mod.name + L" の設定を保存しました。");
        // Reload schema & metadata (e.g. iconPath might have changed!)
        ModEntry& mutMod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
        if (mutMod.hasGetInfo) {
            QueryModInfo(mutMod, g_app.modsDir);
        }
        UpdateRightPaneForSelection();
        SetCfgStatus(L"設定を保存しました。");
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

    for (const auto& b : g_app.dynamicBindings) {
        if (b.auxCtrlId != ctrlId) continue;
        if (b.itemIndex >= g_app.currentConfigItems.size()) return;
        const ConfigItem& item = g_app.currentConfigItems[b.itemIndex];

        if (b.type == ConfigItemType::FilePath) {
            if (item.isFolder) {
                std::wstring chosen;
                if (BrowseForFolder(g_app.hwndMain, g_app.modsDir, chosen)) {
                    SetWindowTextW(b.hwndMain, chosen.c_str());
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
                    // If inside modsDir, store relative path for portability
                    std::wstring prefix = ToLower(g_app.modsDir + L"\\");
                    if (ToLower(selected).rfind(prefix, 0) == 0) {
                        selected = selected.substr(prefix.size());
                    }
                    SetWindowTextW(b.hwndMain, selected.c_str());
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
            // Reload schema in case action modified settings
            UpdateRightPaneForSelection();
            return;
        }
    }
}

// ============================================================================
// Launcher Settings Modal Dialog (config.ini)
// ============================================================================

struct LauncherDlgState {
    HWND hwndEdit = nullptr;
    bool done = false;
};

LRESULT CALLBACK LauncherDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<LauncherDlgState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            st = reinterpret_cast<LauncherDlgState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            int pad = g_app.S(16);
            int w = g_app.S(500);
            HWND hLbl = CreateWindowExW(0, L"STATIC",
                L"UWP 版 Minecraft Education の AppUserModelId (AUMID):",
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                pad, pad, w - pad * 2, g_app.S(22), hwnd, nullptr, g_app.hInst, nullptr);
            SendMessageW(hLbl, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);

            std::wstring curAumid = ReadIniString(g_app.iniPath, L"UWP", L"AppUserModelId", kDefaultUwpAumid);
            st->hwndEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", curAumid.c_str(),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                pad, pad + g_app.S(26), w - pad * 2, g_app.S(26),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_AUMID_EDIT), g_app.hInst, nullptr);
            SendMessageW(st->hwndEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);

            HWND hDef = CreateWindowExW(0, L"BUTTON", L"デフォルトに戻す",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                pad, pad + g_app.S(66), g_app.S(130), g_app.S(28),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_AUMID_DEFAULT), g_app.hInst, nullptr);
            SendMessageW(hDef, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);

            HWND hOk = CreateWindowExW(0, L"BUTTON", L"保存",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                w - pad - g_app.S(176), pad + g_app.S(66), g_app.S(84), g_app.S(28),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_OK), g_app.hInst, nullptr);
            SendMessageW(hOk, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);

            HWND hCancel = CreateWindowExW(0, L"BUTTON", L"キャンセル",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                w - pad - g_app.S(84), pad + g_app.S(66), g_app.S(84), g_app.S(28),
                hwnd, reinterpret_cast<HMENU>(IDC_DLG_CANCEL), g_app.hInst, nullptr);
            SendMessageW(hCancel, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == IDC_DLG_AUMID_DEFAULT && st) {
                SetWindowTextW(st->hwndEdit, kDefaultUwpAumid);
                return 0;
            }
            if (id == IDC_DLG_OK && st) {
                std::wstring val = WideTrim(GetControlText(st->hwndEdit));
                if (val.empty()) val = kDefaultUwpAumid;
                WritePrivateProfileStringW(L"UWP", L"AppUserModelId", val.c_str(), g_app.iniPath.c_str());
                SetStatus(L"ランチャー設定 (config.ini) を保存しました。");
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
    int w = g_app.S(516);
    int h = g_app.S(156);
    RECT rcParent{};
    GetWindowRect(g_app.hwndMain, &rcParent);
    int x = rcParent.left + ((rcParent.right - rcParent.left) - w) / 2;
    int y = rcParent.top + ((rcParent.bottom - rcParent.top) - h) / 2;

    EnableWindow(g_app.hwndMain, FALSE);
    HWND hDlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        kLauncherDlgClass,
        L"EducationDLL - ランチャー設定",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        x, y, w, h,
        g_app.hwndMain, nullptr, g_app.hInst, &st);

    MSG msg{};
    while (!st.done && IsWindow(hDlg) && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(g_app.hwndMain, TRUE);
    SetForegroundWindow(g_app.hwndMain);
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
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (HIWORD(wParam) == BN_CLICKED && id >= IDC_DYNAMIC_BTN_BASE) {
                HandleDynamicButtonClick(id);
                return 0;
            }
            break;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(32, 32, 36));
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
// Main Window Layout & Painting
// ============================================================================

void LayoutMainWindow() {
    if (!g_app.hwndMain) return;
    RECT rc{};
    GetClientRect(g_app.hwndMain, &rc);
    int W = rc.right - rc.left;
    int H = rc.bottom - rc.top;

    int pad = g_app.S(12);
    int toolbarH = g_app.S(48);
    int statusH = g_app.S(26);

    // Top toolbar buttons (right-to-left placement)
    int btnH = g_app.S(30);
    int btnY = (toolbarH - btnH) / 2;
    int rx = W - pad;

    auto placeRightBtn = [&](HWND h, int w) {
        rx -= w;
        MoveWindow(h, rx, btnY, w, btnH, TRUE);
        rx -= g_app.S(8);
    };

    placeRightBtn(g_app.hwndBtnLaunchMc, g_app.S(136));
    placeRightBtn(g_app.hwndBtnLauncherCfg, g_app.S(112));
    placeRightBtn(g_app.hwndBtnRefresh, g_app.S(84));
    placeRightBtn(g_app.hwndBtnOpenMods, g_app.S(108));
    placeRightBtn(g_app.hwndBtnAdd, g_app.S(110));

    int searchW = std::max(g_app.S(140), rx - pad);
    MoveWindow(g_app.hwndSearch, pad, btnY + g_app.S(2), searchW, btnH - g_app.S(4), TRUE);

    // Body area
    int bodyTop = toolbarH + pad;
    int bodyH = std::max(g_app.S(200), H - bodyTop - statusH - pad);
    int leftW = std::min(g_app.S(320), std::max(g_app.S(240), W / 3));

    MoveWindow(g_app.hwndLeftHeader, pad, bodyTop, leftW, g_app.S(22), TRUE);
    MoveWindow(g_app.hwndModList, pad, bodyTop + g_app.S(24), leftW, bodyH - g_app.S(24), TRUE);

    // Resize ListView columns nicely
    int col2W = g_app.S(54);
    int col1W = g_app.S(64);
    int col0W = std::max(g_app.S(100), leftW - col1W - col2W - g_app.S(24));
    ListView_SetColumnWidth(g_app.hwndModList, 0, col0W);
    ListView_SetColumnWidth(g_app.hwndModList, 1, col1W);
    ListView_SetColumnWidth(g_app.hwndModList, 2, col2W);

    // Right pane
    int rightX = pad + leftW + pad;
    int rightW = std::max(g_app.S(300), W - rightX - pad);
    int headerH = g_app.S(142);
    int saveBarH = g_app.S(44);

    g_app.rcRightHeader = { rightX, bodyTop, rightX + rightW, bodyTop + headerH };
    g_app.rcRightPanel = { rightX, bodyTop + headerH + g_app.S(8), rightX + rightW, bodyTop + bodyH - saveBarH - g_app.S(6) };
    g_app.rcBottomSaveBar = { rightX, bodyTop + bodyH - saveBarH, rightX + rightW, bodyTop + bodyH };

    // Right header action buttons
    int abY = g_app.rcRightHeader.bottom - g_app.S(34);
    int abX = rightX + g_app.S(12);
    int abH = g_app.S(26);
    MoveWindow(g_app.hwndBtnToggle, abX, abY, g_app.S(92), abH, TRUE); abX += g_app.S(98);
    MoveWindow(g_app.hwndBtnDelete, abX, abY, g_app.S(66), abH, TRUE); abX += g_app.S(72);
    MoveWindow(g_app.hwndBtnHomepage, abX, abY, g_app.S(86), abH, TRUE); abX += g_app.S(92);
    MoveWindow(g_app.hwndBtnCustomCfg, abX, abY, g_app.S(152), abH, TRUE); abX += g_app.S(158);
    MoveWindow(g_app.hwndBtnOpenIni, abX, abY, g_app.S(92), abH, TRUE);

    // Scroll panel
    MoveWindow(g_app.hwndScrollPanel,
        g_app.rcRightPanel.left,
        g_app.rcRightPanel.top,
        g_app.rcRightPanel.right - g_app.rcRightPanel.left,
        std::max(g_app.S(80), static_cast<int>(g_app.rcRightPanel.bottom - g_app.rcRightPanel.top)),
        TRUE);

    // Bottom save bar
    int sbY = g_app.rcBottomSaveBar.top + g_app.S(7);
    int sbH = g_app.S(30);
    MoveWindow(g_app.hwndBtnSave, g_app.rcBottomSaveBar.right - g_app.S(116), sbY, g_app.S(108), sbH, TRUE);
    MoveWindow(g_app.hwndBtnReset, g_app.rcBottomSaveBar.right - g_app.S(232), sbY, g_app.S(108), sbH, TRUE);
    MoveWindow(g_app.hwndCfgStatus, g_app.rcBottomSaveBar.left + g_app.S(8), sbY + g_app.S(5),
        std::max(g_app.S(80), static_cast<int>(g_app.rcBottomSaveBar.right - g_app.rcBottomSaveBar.left) - g_app.S(250)),
        g_app.S(22), TRUE);

    // Bottom status bar
    MoveWindow(g_app.hwndStatusLabel, pad, H - statusH + g_app.S(3), W - pad * 2, g_app.S(20), TRUE);

    UpdateScrollBar();
    InvalidateRect(g_app.hwndMain, nullptr, TRUE);
}

void PaintMainWindow(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);

    RECT rc{};
    GetClientRect(hwnd, &rc);
    FillRect(hdc, &rc, g_app.hBrBg);

    // Top toolbar background
    RECT rcTb = { 0, 0, rc.right, g_app.S(48) };
    FillRect(hdc, &rcTb, g_app.hBrToolbar);
    HPEN hPenLine = CreatePen(PS_SOLID, 1, RGB(218, 222, 230));
    HPEN hOldPen = static_cast<HPEN>(SelectObject(hdc, hPenLine));
    MoveToEx(hdc, 0, rcTb.bottom - 1, nullptr);
    LineTo(hdc, rc.right, rcTb.bottom - 1);

    // Right info card background
    FillRect(hdc, &g_app.rcRightHeader, g_app.hBrCard);
    HBRUSH hBorderBr = CreateSolidBrush(RGB(218, 222, 230));
    FrameRect(hdc, &g_app.rcRightHeader, hBorderBr);

    // Right save bar background
    FillRect(hdc, &g_app.rcBottomSaveBar, g_app.hBrCard);
    FrameRect(hdc, &g_app.rcBottomSaveBar, hBorderBr);

    // Scroll panel border (1px outside)
    RECT rcScrollBorder = g_app.rcRightPanel;
    InflateRect(&rcScrollBorder, 1, 1);
    FrameRect(hdc, &rcScrollBorder, hBorderBr);

    SetBkMode(hdc, TRANSPARENT);

    if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
        const ModEntry& m = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
        int pad = g_app.S(14);
        int iconSize = g_app.S(54);
        int iconX = g_app.rcRightHeader.left + pad;
        int iconY = g_app.rcRightHeader.top + pad;

        // Draw icon (GDI+ image or placeholder badge)
        {
            Gdiplus::Graphics g(hdc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            if (g_app.currentIcon) {
                g.DrawImage(g_app.currentIcon.get(), iconX, iconY, iconSize, iconSize);
            } else {
                Gdiplus::SolidBrush br(m.enabled ? Gdiplus::Color(255, 58, 123, 213) : Gdiplus::Color(255, 145, 152, 165));
                g.FillRectangle(&br, iconX, iconY, iconSize, iconSize);
                Gdiplus::FontFamily ff(L"Yu Gothic UI");
                Gdiplus::Font f(&ff, static_cast<Gdiplus::REAL>(g_app.S(22)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
                Gdiplus::SolidBrush wbr(Gdiplus::Color(255, 255, 255, 255));
                Gdiplus::StringFormat sf;
                sf.SetAlignment(Gdiplus::StringAlignmentCenter);
                sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                std::wstring initial = m.name.empty() ? L"M" : m.name.substr(0, 1);
                Gdiplus::RectF rf(static_cast<Gdiplus::REAL>(iconX), static_cast<Gdiplus::REAL>(iconY),
                                  static_cast<Gdiplus::REAL>(iconSize), static_cast<Gdiplus::REAL>(iconSize));
                g.DrawString(initial.c_str(), -1, &f, rf, &sf, &wbr);
            }
        }

        int textX = iconX + iconSize + g_app.S(14);
        int textRight = g_app.rcRightHeader.right - pad;

        // Title + Version + Status
        HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_app.hFontTitle));
        SetTextColor(hdc, RGB(24, 28, 36));
        std::wstring titleLine = m.name;
        if (!m.version.empty() && m.version != L"-") {
            titleLine += L"  v" + m.version;
        }
        titleLine += m.enabled ? L"  [有効]" : L"  [無効]";
        RECT rcTitle = { textX, iconY - g_app.S(2), textRight, iconY + g_app.S(26) };
        DrawTextW(hdc, titleLine.c_str(), -1, &rcTitle, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        // Author & File info
        SelectObject(hdc, g_app.hFontSmall);
        SetTextColor(hdc, RGB(95, 104, 118));
        std::wstring metaLine = L"作者: " + m.author + L"   |   ファイル: mods\\" + m.fileName;
        if (m.SupportsApi()) metaLine += L"   |   ModMenu API 対応";
        RECT rcMeta = { textX, iconY + g_app.S(25), textRight, iconY + g_app.S(43) };
        DrawTextW(hdc, metaLine.c_str(), -1, &rcMeta, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        // Description
        SelectObject(hdc, g_app.hFontNormal);
        SetTextColor(hdc, RGB(50, 56, 66));
        RECT rcDesc = { textX, iconY + g_app.S(45), textRight, g_app.rcRightHeader.bottom - g_app.S(40) };
        DrawTextW(hdc, m.description.c_str(), -1, &rcDesc, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);

        SelectObject(hdc, oldFont);
    } else {
        HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_app.hFontTitle));
        SetTextColor(hdc, RGB(110, 118, 130));
        RECT rcEmpty = g_app.rcRightHeader;
        InflateRect(&rcEmpty, -g_app.S(16), -g_app.S(16));
        DrawTextW(hdc, L"Mod が選択されていません", -1, &rcEmpty, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, oldFont);
    }

    DeleteObject(hBorderBr);
    SelectObject(hdc, hOldPen);
    DeleteObject(hPenLine);
    EndPaint(hwnd, &ps);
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

            g_app.hBrBg = CreateSolidBrush(RGB(243, 245, 249));
            g_app.hBrCard = CreateSolidBrush(RGB(255, 255, 255));
            g_app.hBrToolbar = CreateSolidBrush(RGB(255, 255, 255));

            auto mkBtn = [&](const wchar_t* text, int id, DWORD extra = 0) {
                HWND h = CreateWindowExW(0, L"BUTTON", text,
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON | extra,
                    0, 0, 100, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_app.hInst, nullptr);
                SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
                return h;
            };

            g_app.hwndSearch = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                0, 0, 200, 26, hwnd, reinterpret_cast<HMENU>(IDC_SEARCH_EDIT), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndSearch, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontNormal), TRUE);
            SendMessageW(g_app.hwndSearch, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Mod を検索..."));

            g_app.hwndBtnAdd = mkBtn(L"+ Mod を追加", IDC_BTN_ADD_MOD);
            g_app.hwndBtnOpenMods = mkBtn(L"mods フォルダ", IDC_BTN_OPEN_MODS);
            g_app.hwndBtnRefresh = mkBtn(L"再読み込み", IDC_BTN_REFRESH);
            g_app.hwndBtnLauncherCfg = mkBtn(L"ランチャー設定", IDC_BTN_LAUNCHER_CFG);
            g_app.hwndBtnLaunchMc = mkBtn(L"▶ Minecraft 起動", IDC_BTN_LAUNCH_MC, BS_DEFPUSHBUTTON);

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

            LVCOLUMNW col{};
            col.mask = LVCF_TEXT | LVCF_WIDTH;
            col.pszText = const_cast<LPWSTR>(L"Mod 名");
            col.cx = g_app.S(160);
            ListView_InsertColumn(g_app.hwndModList, 0, &col);
            col.pszText = const_cast<LPWSTR>(L"Ver");
            col.cx = g_app.S(60);
            ListView_InsertColumn(g_app.hwndModList, 1, &col);
            col.pszText = const_cast<LPWSTR>(L"設定");
            col.cx = g_app.S(50);
            ListView_InsertColumn(g_app.hwndModList, 2, &col);

            g_app.hwndBtnToggle = mkBtn(L"無効にする", IDC_BTN_TOGGLE_MOD);
            g_app.hwndBtnDelete = mkBtn(L"削除", IDC_BTN_DELETE_MOD);
            g_app.hwndBtnHomepage = mkBtn(L"Webサイト", IDC_BTN_HOMEPAGE);
            g_app.hwndBtnCustomCfg = mkBtn(L"カスタム設定画面を開く...", IDC_BTN_OPEN_CUSTOM_CFG);
            g_app.hwndBtnOpenIni = mkBtn(L".ini を開く", IDC_BTN_OPEN_INI);

            g_app.hwndScrollPanel = CreateWindowExW(0, kScrollPanelClass, L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN,
                0, 0, 400, 300, hwnd, nullptr, g_app.hInst, nullptr);

            g_app.hwndBtnSave = mkBtn(L"設定を保存", IDC_BTN_SAVE_CFG);
            g_app.hwndBtnReset = mkBtn(L"初期値に戻す", IDC_BTN_RESET_CFG);
            g_app.hwndCfgStatus = CreateWindowExW(0, L"STATIC", L"",
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                0, 0, 200, 20, hwnd, reinterpret_cast<HMENU>(IDC_CFG_STATUS_LABEL), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndCfgStatus, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontSmall), TRUE);

            g_app.hwndStatusLabel = CreateWindowExW(0, L"STATIC",
                L"ヒント: .dll ファイルをウィンドウにドラッグ＆ドロップして Mod を追加できます。",
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                0, 0, 400, 20, hwnd, reinterpret_cast<HMENU>(IDC_STATUS_LABEL), g_app.hInst, nullptr);
            SendMessageW(g_app.hwndStatusLabel, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.hFontSmall), TRUE);

            DragAcceptFiles(hwnd, TRUE);
            LayoutMainWindow();
            RefreshMods();
            return 0;
        }
        case WM_SIZE:
            LayoutMainWindow();
            BuildDynamicConfigControls();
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
        case WM_NOTIFY: {
            auto* hdr = reinterpret_cast<NMHDR*>(lParam);
            if (hdr && hdr->idFrom == IDC_MOD_LIST && hdr->code == LVN_ITEMCHANGED && !g_app.updatingList) {
                auto* nm = reinterpret_cast<NMLISTVIEW*>(lParam);
                // Selection change
                if ((nm->uChanged & LVIF_STATE) && ((nm->uNewState & LVIS_SELECTED) != (nm->uOldState & LVIS_SELECTED))) {
                    if (nm->uNewState & LVIS_SELECTED) {
                        if (nm->iItem >= 0 && nm->iItem < static_cast<int>(g_app.filteredIndices.size())) {
                            g_app.selectedModIndex = static_cast<int>(g_app.filteredIndices[static_cast<size_t>(nm->iItem)]);
                            UpdateRightPaneForSelection();
                        }
                    }
                }
                // Checkbox toggle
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
                            // Update header count & right pane
                            int enabledCount = 0;
                            for (const auto& m : g_app.allMods) if (m.enabled) ++enabledCount;
                            std::wstring headerText = L"インストール済み Mod (" + std::to_wstring(enabledCount) +
                                                      L" / " + std::to_wstring(g_app.allMods.size()) + L" 有効)";
                            SetWindowTextW(g_app.hwndLeftHeader, headerText.c_str());
                            if (g_app.selectedModIndex == static_cast<int>(modIdx)) {
                                UpdateRightPaneForSelection();
                            }
                        }
                    }
                }
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (id == IDC_SEARCH_EDIT && code == EN_CHANGE) {
                std::wstring keep;
                if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
                    keep = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)].baseDllName;
                }
                PopulateModListView(keep);
                return 0;
            }
            if (code == BN_CLICKED) {
                switch (id) {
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
                    case IDC_BTN_LAUNCHER_CFG:
                        OpenLauncherSettingsDialog();
                        return 0;
                    case IDC_BTN_LAUNCH_MC: {
                        std::wstring launcherPath = g_app.exeDir + L"\\EducationDLL.exe";
                        if (!FileExists(launcherPath)) {
                            MessageBoxW(hwnd,
                                (L"EducationDLL.exe が見つかりません:\n" + launcherPath).c_str(),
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
                            if (!url.empty()) {
                                ShellExecuteW(hwnd, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                            }
                        }
                        return 0;
                    }
                    case IDC_BTN_OPEN_CUSTOM_CFG: {
                        if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
                            const auto& mod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
                            InvokeModCustomWindow(mod, hwnd, g_app.modsDir);
                            // Refresh in case custom dialog updated config or metadata
                            ModEntry& mutMod = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)];
                            if (mutMod.hasGetInfo) QueryModInfo(mutMod, g_app.modsDir);
                            UpdateRightPaneForSelection();
                        }
                        return 0;
                    }
                    case IDC_BTN_OPEN_INI: {
                        if (g_app.selectedModIndex >= 0 && g_app.selectedModIndex < static_cast<int>(g_app.allMods.size())) {
                            const auto& ini = g_app.allMods[static_cast<size_t>(g_app.selectedModIndex)].iniPath;
                            if (!ini.empty()) {
                                ShellExecuteW(hwnd, L"open", ini.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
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
                }
            }
            break;
        }
        case WM_MOUSEWHEEL: {
            // Forward mouse wheel to scroll panel if cursor is over it
            POINT pt{ static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
            RECT rc{};
            GetWindowRect(g_app.hwndScrollPanel, &rc);
            if (PtInRect(&rc, pt)) {
                SendMessageW(g_app.hwndScrollPanel, WM_MOUSEWHEEL, wParam, lParam);
                return 0;
            }
            break;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND hCtrl = reinterpret_cast<HWND>(lParam);
            SetBkMode(hdc, TRANSPARENT);
            if (hCtrl == g_app.hwndCfgStatus) {
                SetTextColor(hdc, RGB(30, 126, 68));
                return reinterpret_cast<LRESULT>(g_app.hBrCard);
            }
            SetTextColor(hdc, RGB(60, 66, 76));
            return reinterpret_cast<LRESULT>(g_app.hBrBg);
        }
        case WM_PAINT:
            PaintMainWindow(hwnd);
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = g_app.S(760);
            mmi->ptMinTrackSize.y = g_app.S(500);
            return 0;
        }
        case WM_DESTROY:
            ClearDynamicConfigControls();
            g_app.currentIcon.reset();
            if (g_app.hFontNormal) DeleteObject(g_app.hFontNormal);
            if (g_app.hFontBold) DeleteObject(g_app.hFontBold);
            if (g_app.hFontTitle) DeleteObject(g_app.hFontTitle);
            if (g_app.hFontSmall) DeleteObject(g_app.hFontSmall);
            if (g_app.hBrBg) DeleteObject(g_app.hBrBg);
            if (g_app.hBrCard) DeleteObject(g_app.hBrCard);
            if (g_app.hBrToolbar) DeleteObject(g_app.hBrToolbar);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// Non-GUI Verification Mode (--verify-api <outPath>)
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
        if (m.HasDeclarativeConfig()) {
            std::vector<ConfigItem> items;
            bool ok = LoadModConfigSchema(m, items);
            oss << "  configSchemaOk=" << (ok ? "true" : "false")
                << " | itemCount=" << items.size() << "\n";
            for (const auto& it : items) {
                oss << "    * key=" << WideToUtf8(it.key)
                    << " | label=" << WideToUtf8(it.label) << "\n";
            }
        }
    }

    if (!outPath.empty()) {
        std::ofstream f(outPath, std::ios::binary | std::ios::trunc);
        if (f) {
            f << oss.str();
        }
    }
    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int nCmdShow) {
    // Mark this process as EducationDLL's option.exe host BEFORE loading any mod DLLs
    SetEnvironmentVariableW(EDUMOD_OPTION_HOST_ENV, L"1");

    g_app.hInst = hInstance;
    g_app.exeDir = GetExeDir();
    g_app.modsDir = g_app.exeDir + L"\\mods";
    g_app.iniPath = g_app.exeDir + L"\\config.ini";

    if (!DirectoryExists(g_app.modsDir)) {
        CreateDirectoryW(g_app.modsDir.c_str(), nullptr);
    }

    // Check CLI flags (e.g. --verify-api <outputFile>)
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (wcscmp(argv[i], L"--verify-api") == 0) {
                std::wstring outFile = (i + 1 < argc) ? argv[i + 1] : L"";
                LocalFree(argv);
                return RunVerifyApiMode(g_app.modsDir, outFile);
            }
        }
        LocalFree(argv);
    }

    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_UPDOWN_CLASS | ICC_STANDARD_CLASSES;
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

    int initW = 980;
    int initH = 660;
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
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(gdiToken);
    if (SUCCEEDED(hrCom)) CoUninitialize();
    return static_cast<int>(msg.wParam);
}
