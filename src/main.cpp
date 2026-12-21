#include <windows.h>
#include <aclapi.h>
#include <appmodel.h>
#include <sddl.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <string>
#include <vector>

namespace {

constexpr const wchar_t* kDefaultUwpAumid =
    L"Microsoft.MinecraftEducationEdition_8wekyb3d8bbwe!Microsoft.MinecraftEducationEdition";
constexpr const wchar_t* kUwpPackagePrefix = L"Microsoft.MinecraftEducationEdition";
constexpr const char* kOptionalInitExport = "InitializeHooks";

std::wstring ToLower(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) {
        return static_cast<wchar_t>(towlower(c));
    });
    return s;
}

std::wstring GetExeDir() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(_countof(buf)));
    if (len == 0 || len >= _countof(buf)) return L"";
    std::wstring path(buf, len);
    size_t pos = path.find_last_of(L"\\/");
    return (pos != std::wstring::npos) ? path.substr(0, pos) : path;
}

bool DirectoryExists(const std::wstring& path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

bool FileExists(const std::wstring& path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

std::wstring ReadIniString(const std::wstring& iniPath, const wchar_t* section, const wchar_t* key, const wchar_t* defVal) {
    wchar_t buf[MAX_PATH * 4]{};
    GetPrivateProfileStringW(section, key, defVal, buf, static_cast<DWORD>(_countof(buf)), iniPath.c_str());
    return std::wstring(buf);
}

void ShowError(const std::wstring& msg, bool silent) {
    if (!silent) {
        MessageBoxW(nullptr, msg.c_str(), L"EducationDLL - Error", MB_OK | MB_ICONERROR);
    }
}

bool GrantAppContainerAccessSingle(const std::wstring& path, DWORD accessMask, bool isDir) {
    PSID pAppPkgSid = nullptr;
    if (!ConvertStringSidToSidW(L"S-1-15-2-1", &pAppPkgSid)) {
        return false;
    }

    PACL pOldDacl = nullptr;
    PSECURITY_DESCRIPTOR pSD = nullptr;
    DWORD res = GetNamedSecurityInfoW(
        path.c_str(),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION,
        nullptr, nullptr, &pOldDacl, nullptr, &pSD);

    if (res != ERROR_SUCCESS) {
        LocalFree(pAppPkgSid);
        return false;
    }

    EXPLICIT_ACCESSW ea{};
    ea.grfAccessPermissions = accessMask;
    ea.grfAccessMode = GRANT_ACCESS;
    ea.grfInheritance = isDir ? SUB_CONTAINERS_AND_OBJECTS_INHERIT : NO_INHERITANCE;
    ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea.Trustee.ptstrName = reinterpret_cast<LPWSTR>(pAppPkgSid);

    PACL pNewDacl = nullptr;
    res = SetEntriesInAclW(1, &ea, pOldDacl, &pNewDacl);
    if (res == ERROR_SUCCESS) {
        res = SetNamedSecurityInfoW(
            const_cast<LPWSTR>(path.c_str()),
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION,
            nullptr, nullptr, pNewDacl, nullptr);
        LocalFree(pNewDacl);
    }

    if (pSD) LocalFree(pSD);
    LocalFree(pAppPkgSid);
    return res == ERROR_SUCCESS;
}

void GrantAppContainerAccessRecursive(const std::wstring& dirPath, DWORD dirMask, DWORD fileMask) {
    GrantAppContainerAccessSingle(dirPath, dirMask, true);

    WIN32_FIND_DATAW fd{};
    std::wstring pattern = dirPath + L"\\*";
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) {
        return;
    }

    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) {
            continue;
        }
        std::wstring child = dirPath + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            GrantAppContainerAccessRecursive(child, dirMask, fileMask);
        } else {
            GrantAppContainerAccessSingle(child, fileMask, false);
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
}

std::vector<std::wstring> CollectModDlls(const std::wstring& modsDir) {
    std::vector<std::wstring> dlls;
    WIN32_FIND_DATAW fd{};
    std::wstring pattern = modsDir + L"\\*.dll";
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) {
        return dlls;
    }

    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            dlls.push_back(modsDir + L"\\" + fd.cFileName);
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
    std::sort(dlls.begin(), dlls.end(), [](const std::wstring& a, const std::wstring& b) {
        return ToLower(a) < ToLower(b);
    });
    return dlls;
}

std::vector<DWORD> FindRunningUwpMinecraftEduPids() {
    std::vector<DWORD> pids;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return pids;
    }

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"Minecraft.Windows.exe") == 0) {
                HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
                if (hProc) {
                    UINT32 len = 0;
                    LONG rc = GetPackageFullName(hProc, &len, nullptr);
                    if (rc == ERROR_INSUFFICIENT_BUFFER && len > 0) {
                        std::wstring pkg(len, L'\0');
                        if (GetPackageFullName(hProc, &len, pkg.data()) == ERROR_SUCCESS) {
                            if (ToLower(pkg).find(ToLower(kUwpPackagePrefix)) != std::wstring::npos) {
                                pids.push_back(pe.th32ProcessID);
                            }
                        }
                    }
                    CloseHandle(hProc);
                }
            }
        } while (Process32NextW(snap, &pe));
    }

    CloseHandle(snap);
    return pids;
}

void TerminatePidsAndWait(const std::vector<DWORD>& pids) {
    std::vector<HANDLE> handles;
    for (DWORD pid : pids) {
        HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
        if (h) {
            TerminateProcess(h, 0);
            handles.push_back(h);
        }
    }
    if (!handles.empty()) {
        WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(), TRUE, 5000);
        for (HANDLE h : handles) {
            CloseHandle(h);
        }
        Sleep(400);
    }
}

bool LaunchUwpApp(const std::wstring& aumid, DWORD& outPid, HRESULT& outHr) {
    outPid = 0;
    outHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool comInit = SUCCEEDED(outHr);
    if (outHr == RPC_E_CHANGED_MODE) {
        comInit = false;
    } else if (FAILED(outHr)) {
        return false;
    }

    IApplicationActivationManager* pActivator = nullptr;
    outHr = CoCreateInstance(
        CLSID_ApplicationActivationManager,
        nullptr,
        CLSCTX_LOCAL_SERVER,
        IID_PPV_ARGS(&pActivator));

    if (SUCCEEDED(outHr) && pActivator) {
        outHr = pActivator->ActivateApplication(aumid.c_str(), nullptr, AO_NONE, &outPid);
        pActivator->Release();
    }

    if (comInit) {
        CoUninitialize();
    }
    return SUCCEEDED(outHr) && outPid != 0;
}

uintptr_t FindRemoteModuleBase(DWORD pid, const std::wstring& moduleFileName) {
    std::wstring targetLower = ToLower(moduleFileName);
    for (int attempt = 0; attempt < 30; ++attempt) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
        if (snap != INVALID_HANDLE_VALUE) {
            MODULEENTRY32W me{};
            me.dwSize = sizeof(me);
            if (Module32FirstW(snap, &me)) {
                do {
                    if (ToLower(me.szModule) == targetLower) {
                        uintptr_t base = reinterpret_cast<uintptr_t>(me.modBaseAddr);
                        CloseHandle(snap);
                        return base;
                    }
                } while (Module32NextW(snap, &me));
            }
            CloseHandle(snap);
        }
        Sleep(50);
    }
    return 0;
}

bool GetOptionalExportRva(const std::wstring& dllPath, const char* exportName, uintptr_t& outRva) {
    HMODULE hMod = LoadLibraryExW(dllPath.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!hMod) return false;
    FARPROC proc = GetProcAddress(hMod, exportName);
    if (!proc) {
        FreeLibrary(hMod);
        return false;
    }
    outRva = reinterpret_cast<uintptr_t>(proc) - reinterpret_cast<uintptr_t>(hMod);
    FreeLibrary(hMod);
    return true;
}

bool InjectSingleDll(HANDLE hProcess, DWORD pid, const std::wstring& dllPath, std::wstring& errOut) {
    size_t bytes = (dllPath.size() + 1) * sizeof(wchar_t);
    LPVOID remoteMem = VirtualAllocEx(hProcess, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remoteMem) {
        errOut = L"VirtualAllocEx failed (error=" + std::to_wstring(GetLastError()) + L")";
        return false;
    }

    if (!WriteProcessMemory(hProcess, remoteMem, dllPath.c_str(), bytes, nullptr)) {
        errOut = L"WriteProcessMemory failed (error=" + std::to_wstring(GetLastError()) + L")";
        VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
        return false;
    }

    HMODULE hKernel32 = GetModuleHandleW(L"kernel32.dll");
    FARPROC pLoadLibraryW = hKernel32 ? GetProcAddress(hKernel32, "LoadLibraryW") : nullptr;
    if (!pLoadLibraryW) {
        errOut = L"kernel32!LoadLibraryW not found";
        VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
        return false;
    }

    HANDLE hLoadThread = CreateRemoteThread(
        hProcess, nullptr, 0,
        reinterpret_cast<LPTHREAD_START_ROUTINE>(pLoadLibraryW),
        remoteMem, 0, nullptr);
    if (!hLoadThread) {
        errOut = L"CreateRemoteThread(LoadLibraryW) failed (error=" + std::to_wstring(GetLastError()) + L")";
        VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
        return false;
    }

    DWORD waitRes = WaitForSingleObject(hLoadThread, 15000);
    CloseHandle(hLoadThread);
    VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);

    if (waitRes != WAIT_OBJECT_0) {
        errOut = L"LoadLibraryW timed out";
        return false;
    }

    size_t slashPos = dllPath.find_last_of(L"\\/");
    std::wstring dllName = (slashPos != std::wstring::npos) ? dllPath.substr(slashPos + 1) : dllPath;
    uintptr_t remoteBase = FindRemoteModuleBase(pid, dllName);
    if (!remoteBase) {
        errOut = L"Module did not load in UWP process (check ACL / architecture)";
        return false;
    }

    // If the DLL exports InitializeHooks (e.g. 4DSkin.dll), call it and wait for completion.
    uintptr_t initRva = 0;
    if (GetOptionalExportRva(dllPath, kOptionalInitExport, initRva)) {
        LPTHREAD_START_ROUTINE remoteInit = reinterpret_cast<LPTHREAD_START_ROUTINE>(remoteBase + initRva);
        HANDLE hInitThread = CreateRemoteThread(hProcess, nullptr, 0, remoteInit, nullptr, 0, nullptr);
        if (hInitThread) {
            WaitForSingleObject(hInitThread, 15000);
            CloseHandle(hInitThread);
        }
    }

    return true;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    std::wstring exeDir = GetExeDir();
    std::wstring iniPath = exeDir + L"\\config.ini";
    std::wstring aumid = ReadIniString(iniPath, L"UWP", L"AppUserModelId", kDefaultUwpAumid);
    bool silent = false;

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring arg = argv[i];
            if (arg == L"--aumid" && i + 1 < argc) {
                aumid = argv[++i];
            } else if (arg == L"--silent") {
                silent = true;
            }
        }
        LocalFree(argv);
    }

    // Ensure mods directory exists
    std::wstring modsDir = exeDir + L"\\mods";
    if (!DirectoryExists(modsDir)) {
        CreateDirectoryW(modsDir.c_str(), nullptr);
    }

    std::vector<std::wstring> dlls = CollectModDlls(modsDir);

    // If UWP Minecraft Education is already running, restart so mods load before initialization
    std::vector<DWORD> runningPids = FindRunningUwpMinecraftEduPids();
    if (!runningPids.empty()) {
        bool restart = silent;
        if (!silent) {
            int res = MessageBoxW(
                nullptr,
                L"UWP 版 Minecraft Education がすでに起動しています。\n"
                L"mods フォルダの DLL を適用するには一度終了して再起動する必要があります。\n\n"
                L"今すぐ再起動しますか？",
                L"EducationDLL - 再起動確認",
                MB_YESNO | MB_ICONQUESTION);
            restart = (res == IDYES);
        }
        if (!restart) {
            return 0;
        }
        TerminatePidsAndWait(runningPids);
    }

    // Grant AppContainer (ALL APPLICATION PACKAGES) permissions on mods/ (read+write+execute so DLLs can load, read assets, and write logs)
    GrantAppContainerAccessRecursive(
        modsDir,
        GENERIC_READ | GENERIC_WRITE | GENERIC_EXECUTE,
        GENERIC_READ | GENERIC_WRITE | GENERIC_EXECUTE);

    // Also grant access if persona/, shaders/, or config.ini sits next to EducationDLL.exe
    std::wstring rootPersona = exeDir + L"\\persona";
    if (DirectoryExists(rootPersona)) {
        GrantAppContainerAccessRecursive(rootPersona, GENERIC_READ | GENERIC_EXECUTE, GENERIC_READ);
    }
    std::wstring rootShaders = exeDir + L"\\shaders";
    if (DirectoryExists(rootShaders)) {
        GrantAppContainerAccessRecursive(rootShaders, GENERIC_READ | GENERIC_EXECUTE, GENERIC_READ);
    }
    if (FileExists(iniPath)) {
        GrantAppContainerAccessSingle(iniPath, GENERIC_READ, false);
    }

    // Launch UWP Minecraft Education
    DWORD pid = 0;
    HRESULT hr = S_OK;
    if (!LaunchUwpApp(aumid, pid, hr)) {
        wchar_t hrBuf[32]{};
        std::swprintf(hrBuf, _countof(hrBuf), L"0x%08X", static_cast<unsigned int>(hr));
        ShowError(
            L"UWP 版 Minecraft Education の起動に失敗しました (HRESULT=" + std::wstring(hrBuf) + L")\n\n"
            L"AUMID: " + aumid,
            silent);
        return 1;
    }

    if (dlls.empty()) {
        return 0;
    }

    HANDLE hProcess = nullptr;
    for (int attempt = 0; attempt < 20; ++attempt) {
        hProcess = OpenProcess(
            PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
            PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
            FALSE,
            pid);
        if (hProcess) break;
        Sleep(25);
    }

    if (!hProcess) {
        ShowError(L"UWP プロセスのオープンに失敗しました (PID=" + std::to_wstring(pid) +
                  L", error=" + std::to_wstring(GetLastError()) + L")", silent);
        return 1;
    }

    std::wstring errors;
    for (const auto& dllPath : dlls) {
        std::wstring err;
        if (!InjectSingleDll(hProcess, pid, dllPath, err)) {
            errors += dllPath + L"\n  -> " + err + L"\n";
        }
    }

    CloseHandle(hProcess);

    if (!errors.empty()) {
        ShowError(L"一部の DLL の読み込みに失敗しました:\n\n" + errors, silent);
        return 1;
    }

    return 0;
}
