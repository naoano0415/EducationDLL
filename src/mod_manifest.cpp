#include "mod_manifest.h"
#include "json_mini.h"

#include <bcrypt.h>
#include <winhttp.h>

#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <fstream>
#include <vector>

namespace edudll {
namespace {

constexpr const wchar_t* kUserAgent = L"EducationDLL-Option/1.0";
constexpr DWORD kMaxDownloadBytes = 128u * 1024u * 1024u; // 128 MB safety limit
constexpr DWORD kMaxManifestBytes = 8u * 1024u * 1024u;   // 8 MB safety limit

std::wstring ToLowerW(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) {
        return static_cast<wchar_t>(towlower(c));
    });
    return s;
}

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), len);
    return out;
}

std::wstring TrimW(const std::wstring& s) {
    size_t a = 0;
    while (a < s.size() && iswspace(s[a])) ++a;
    size_t b = s.size();
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

std::wstring WinHttpErrorMessage(const wchar_t* prefix, DWORD err) {
    wchar_t buf[128]{};
    std::swprintf(buf, _countof(buf), L"%s (エラーコード: %lu)", prefix, err);
    return buf;
}

struct ParsedUrl {
    bool isHttps = false;
    INTERNET_PORT port = 0;
    std::wstring host;
    std::wstring pathAndQuery;
};

bool CrackHttpUrl(const std::wstring& url, ParsedUrl& out, std::wstring& outErr) {
    if (url.empty()) {
        outErr = L"URL が空です。";
        return false;
    }

    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.dwSchemeLength = static_cast<DWORD>(-1);
    uc.dwHostNameLength = static_cast<DWORD>(-1);
    uc.dwUrlPathLength = static_cast<DWORD>(-1);
    uc.dwExtraInfoLength = static_cast<DWORD>(-1);

    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) {
        outErr = L"URL の形式が正しくありません。http:// または https:// で始まる URL を指定してください。";
        return false;
    }

    std::wstring scheme(uc.lpszScheme, uc.dwSchemeLength);
    scheme = ToLowerW(scheme);
    if (scheme == L"https") {
        out.isHttps = true;
    } else if (scheme == L"http") {
        out.isHttps = false;
    } else {
        outErr = L"未対応のプロトコルです（http / https のみ対応）。";
        return false;
    }

    out.port = uc.nPort;
    out.host.assign(uc.lpszHostName, uc.dwHostNameLength);
    out.pathAndQuery.assign(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (uc.dwExtraInfoLength > 0 && uc.lpszExtraInfo) {
        out.pathAndQuery.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    }
    if (out.pathAndQuery.empty()) {
        out.pathAndQuery = L"/";
    }
    return true;
}

class WinHttpHandle {
public:
    WinHttpHandle() = default;
    explicit WinHttpHandle(HINTERNET h) : h_(h) {}
    ~WinHttpHandle() { Reset(); }

    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;

    HINTERNET get() const { return h_; }
    explicit operator bool() const { return h_ != nullptr; }

    void Reset(HINTERNET h = nullptr) {
        if (h_) WinHttpCloseHandle(h_);
        h_ = h;
    }

private:
    HINTERNET h_ = nullptr;
};

bool ParseManifestJsonText(const std::string& jsonText, const std::wstring& source, bool isRemote, ModManifest& out, std::wstring& outErr) {
    json::Value root;
    std::string parseErr;
    if (!json::Parse(jsonText, root, parseErr)) {
        outErr = L"マニフェスト JSON の解析に失敗しました: " + Utf8ToWide(parseErr);
        return false;
    }
    if (!root.IsObject()) {
        outErr = L"マニフェスト JSON のルートはオブジェクトである必要があります。";
        return false;
    }

    ModManifest manifest;
    manifest.schemaVersion = static_cast<int>(root.GetInt("schemaVersion", 1));
    manifest.name = Utf8ToWide(root.GetString("name", "EducationDLL Mod Catalog"));
    manifest.updatedAt = Utf8ToWide(root.GetString("updatedAt", ""));
    manifest.source = source;
    manifest.isRemote = isRemote;

    const json::Value* modsArr = root.Get("mods");
    if (!modsArr || !modsArr->IsArray()) {
        outErr = L"マニフェスト JSON に 'mods' 配列がありません。";
        return false;
    }

    for (const auto& item : modsArr->arrVal) {
        if (!item.IsObject()) continue;
        ManifestModEntry e;
        e.id = TrimW(Utf8ToWide(item.GetString("id", "")));
        e.name = TrimW(Utf8ToWide(item.GetString("name", "")));
        e.version = TrimW(Utf8ToWide(item.GetString("version", "")));
        e.author = TrimW(Utf8ToWide(item.GetString("author", "不明")));
        e.description = Utf8ToWide(item.GetString("description", ""));
        e.category = TrimW(Utf8ToWide(item.GetString("category", "その他")));
        e.repo = TrimW(Utf8ToWide(item.GetString("repo", "")));
        e.fileName = TrimW(Utf8ToWide(item.GetString("fileName", "")));
        e.downloadUrl = TrimW(Utf8ToWide(item.GetString("downloadUrl", "")));
        e.homepage = TrimW(Utf8ToWide(item.GetString("homepage", "")));
        e.sha256 = ToLowerW(TrimW(Utf8ToWide(item.GetString("sha256", ""))));
        int64_t sz = item.GetInt("sizeBytes", 0);
        e.sizeBytes = (sz > 0) ? static_cast<uint64_t>(sz) : 0;

        if (const json::Value* tags = item.Get("tags"); tags && tags->IsArray()) {
            for (const auto& t : tags->arrVal) {
                if (t.IsString()) {
                    e.tags.push_back(TrimW(Utf8ToWide(t.strVal)));
                }
            }
        }

        if (e.fileName.empty() && !e.downloadUrl.empty()) {
            e.fileName = ExtractFileNameFromUrl(e.downloadUrl);
        }
        // Auto-populate downloadUrl and homepage from GitHub repo when omitted
        if (!e.repo.empty()) {
            if (e.downloadUrl.empty() && !e.fileName.empty()) {
                e.downloadUrl = L"https://github.com/" + e.repo + L"/releases/latest/download/" + e.fileName;
            }
            if (e.homepage.empty()) {
                e.homepage = L"https://github.com/" + e.repo;
            }
        }
        if (e.name.empty()) {
            e.name = e.fileName.empty() ? e.id : e.fileName;
        }
        if (e.id.empty()) {
            e.id = ToLowerW(e.name);
        }
        if (e.category.empty()) {
            e.category = L"その他";
        }
        if (e.downloadUrl.empty() || !IsSafeDllFileName(e.fileName)) {
            continue;
        }

        manifest.mods.push_back(std::move(e));
    }

    out = std::move(manifest);
    return true;
}

bool CheckPeHeader(const std::wstring& filePath) {
    HANDLE hFile = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;
    BYTE magic[2]{};
    DWORD read = 0;
    BOOL ok = ReadFile(hFile, magic, 2, &read, nullptr);
    CloseHandle(hFile);
    return ok && read == 2 && magic[0] == 'M' && magic[1] == 'Z';
}

bool HttpGetToSink(
    const std::wstring& url,
    uint64_t maxBytes,
    const std::function<bool(const BYTE*, DWORD)>& writeChunk,
    const DownloadProgressFn& onProgress,
    std::atomic<bool>* cancelFlag,
    std::wstring& outErr) {
    ParsedUrl purl;
    if (!CrackHttpUrl(url, purl, outErr)) {
        return false;
    }

    WinHttpHandle hSession(WinHttpOpen(
        kUserAgent,
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0));
    if (!hSession) {
        outErr = WinHttpErrorMessage(L"HTTP セッションの初期化に失敗しました", GetLastError());
        return false;
    }

    WinHttpSetTimeouts(hSession.get(), 10000, 10000, 15000, 30000);

    // Enable TLS 1.2 / 1.3
    DWORD secProtocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
    WinHttpSetOption(hSession.get(), WINHTTP_OPTION_SECURE_PROTOCOLS, &secProtocols, sizeof(secProtocols));

    WinHttpHandle hConnect(WinHttpConnect(hSession.get(), purl.host.c_str(), purl.port, 0));
    if (!hConnect) {
        outErr = WinHttpErrorMessage(L"サーバーへの接続に失敗しました", GetLastError());
        return false;
    }

    DWORD reqFlags = purl.isHttps ? WINHTTP_FLAG_SECURE : 0;
    WinHttpHandle hRequest(WinHttpOpenRequest(
        hConnect.get(),
        L"GET",
        purl.pathAndQuery.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        reqFlags));
    if (!hRequest) {
        outErr = WinHttpErrorMessage(L"HTTP リクエストの作成に失敗しました", GetLastError());
        return false;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    if (!WinHttpSendRequest(hRequest.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        outErr = WinHttpErrorMessage(L"リクエストの送信に失敗しました", GetLastError());
        return false;
    }

    if (!WinHttpReceiveResponse(hRequest.get(), nullptr)) {
        outErr = WinHttpErrorMessage(L"サーバーからの応答を受信できませんでした", GetLastError());
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(
            hRequest.get(),
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode,
            &statusSize,
            WINHTTP_NO_HEADER_INDEX)) {
        outErr = WinHttpErrorMessage(L"HTTP ステータスコードの取得に失敗しました", GetLastError());
        return false;
    }

    if (statusCode < 200 || statusCode >= 300) {
        outErr = L"サーバーからエラー応答が返されました (HTTP " + std::to_wstring(statusCode) + L")";
        return false;
    }

    uint64_t totalBytes = 0;
    wchar_t lenBuf[64]{};
    DWORD lenBufSize = sizeof(lenBuf);
    if (WinHttpQueryHeaders(
            hRequest.get(),
            WINHTTP_QUERY_CONTENT_LENGTH,
            WINHTTP_HEADER_NAME_BY_INDEX,
            lenBuf,
            &lenBufSize,
            WINHTTP_NO_HEADER_INDEX)) {
        totalBytes = _wcstoui64(lenBuf, nullptr, 10);
    }

    if (totalBytes > maxBytes) {
        outErr = L"ファイルサイズが上限を超えています (" + FormatByteSize(totalBytes) + L")";
        return false;
    }

    std::vector<BYTE> buffer(64 * 1024);
    uint64_t downloaded = 0;

    if (onProgress) {
        onProgress({ 0, totalBytes });
    }

    for (;;) {
        if (cancelFlag && cancelFlag->load()) {
            outErr = L"ダウンロードがキャンセルされました。";
            return false;
        }

        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest.get(), &avail)) {
            outErr = WinHttpErrorMessage(L"受信データの確認に失敗しました", GetLastError());
            return false;
        }
        if (avail == 0) break;

        DWORD toRead = std::min<DWORD>(avail, static_cast<DWORD>(buffer.size()));
        DWORD bytesRead = 0;
        if (!WinHttpReadData(hRequest.get(), buffer.data(), toRead, &bytesRead)) {
            outErr = WinHttpErrorMessage(L"データの読み込みに失敗しました", GetLastError());
            return false;
        }
        if (bytesRead == 0) break;

        downloaded += bytesRead;
        if (downloaded > maxBytes) {
            outErr = L"ダウンロードサイズが上限を超えたため中断しました。";
            return false;
        }

        if (!writeChunk(buffer.data(), bytesRead)) {
            outErr = L"受信データの書き込みに失敗しました。";
            return false;
        }

        if (onProgress) {
            onProgress({ downloaded, totalBytes });
        }
    }

    return true;
}

std::vector<int> ParseVersionParts(const std::wstring& v) {
    std::vector<int> parts;
    size_t i = 0;
    while (i < v.size() && (v[i] == L'v' || v[i] == L'V' || iswspace(v[i]))) ++i;
    while (i < v.size()) {
        if (iswdigit(v[i])) {
            int val = 0;
            while (i < v.size() && iswdigit(v[i])) {
                val = val * 10 + (v[i] - L'0');
                ++i;
            }
            parts.push_back(val);
        } else if (v[i] == L'.' || v[i] == L'-' || v[i] == L'_') {
            ++i;
        } else {
            break;
        }
    }
    return parts;
}

} // namespace

bool LoadManifestFromFile(const std::wstring& filePath, ModManifest& outManifest, std::wstring& outErr) {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs) {
        outErr = L"マニフェストファイルが見つかりません:\n" + filePath;
        return false;
    }
    ifs.seekg(0, std::ios::end);
    std::streamoff size = ifs.tellg();
    if (size < 0 || static_cast<uint64_t>(size) > kMaxManifestBytes) {
        outErr = L"マニフェストファイルが不正または大きすぎます。";
        return false;
    }
    ifs.seekg(0, std::ios::beg);
    std::string content(static_cast<size_t>(size), '\0');
    if (size > 0) {
        ifs.read(content.data(), size);
    }
    return ParseManifestJsonText(content, filePath, false, outManifest, outErr);
}

bool LoadManifestFromUrl(const std::wstring& url, ModManifest& outManifest, std::wstring& outErr) {
    std::string body;
    bool ok = HttpGetToSink(
        url,
        kMaxManifestBytes,
        [&](const BYTE* data, DWORD len) {
            body.append(reinterpret_cast<const char*>(data), len);
            return true;
        },
        nullptr,
        nullptr,
        outErr);
    if (!ok) return false;
    return ParseManifestJsonText(body, url, true, outManifest, outErr);
}

static std::wstring StripLeadingV(std::wstring v) {
    if (!v.empty() && (v[0] == L'v' || v[0] == L'V')) {
        v.erase(v.begin());
    }
    return v;
}

void ResolveManifestLatestReleases(ModManifest& manifest) {
    for (auto& e : manifest.mods) {
        if (e.repo.empty()) continue;

        std::wstring apiUrl = L"https://api.github.com/repos/" + e.repo + L"/releases/latest";
        std::string body;
        std::wstring err;
        bool ok = HttpGetToSink(
            apiUrl,
            2u * 1024u * 1024u,
            [&](const BYTE* data, DWORD len) {
                body.append(reinterpret_cast<const char*>(data), len);
                return true;
            },
            nullptr,
            nullptr,
            err);
        if (!ok) continue;

        json::Value root;
        std::string parseErr;
        if (!json::Parse(body, root, parseErr) || !root.IsObject()) continue;

        std::wstring tag = TrimW(Utf8ToWide(root.GetString("tag_name", "")));
        if (!tag.empty()) {
            e.version = StripLeadingV(tag);
            e.versionResolved = true;
        }

        std::wstring targetFileLower = ToLowerW(e.fileName);
        if (const json::Value* assets = root.Get("assets"); assets && assets->IsArray()) {
            for (const auto& a : assets->arrVal) {
                if (!a.IsObject()) continue;
                std::wstring assetName = TrimW(Utf8ToWide(a.GetString("name", "")));
                if (ToLowerW(assetName) == targetFileLower) {
                    std::wstring url = TrimW(Utf8ToWide(a.GetString("browser_download_url", "")));
                    if (!url.empty()) e.downloadUrl = url;
                    int64_t sz = a.GetInt("size", 0);
                    if (sz > 0) e.sizeBytes = static_cast<uint64_t>(sz);
                    break;
                }
            }
        }
    }
}

bool ComputeFileSha256Hex(const std::wstring& filePath, std::wstring& outHex, std::wstring& outErr) {
    outHex.clear();

    HANDLE hFile = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        outErr = L"ハッシュ検証用にファイルを開けませんでした。";
        return false;
    }

    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    NTSTATUS st = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    if (!BCRYPT_SUCCESS(st)) {
        CloseHandle(hFile);
        outErr = L"SHA-256 プロバイダの初期化に失敗しました。";
        return false;
    }

    DWORD hashObjSize = 0;
    DWORD cbData = 0;
    BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&hashObjSize), sizeof(hashObjSize), &cbData, 0);
    std::vector<UCHAR> hashObj(hashObjSize);

    DWORD hashLen = 0;
    BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLen), sizeof(hashLen), &cbData, 0);
    std::vector<UCHAR> digest(hashLen);

    st = BCryptCreateHash(hAlg, &hHash, hashObj.data(), hashObjSize, nullptr, 0, 0);
    if (!BCRYPT_SUCCESS(st)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        CloseHandle(hFile);
        outErr = L"SHA-256 ハッシュの作成に失敗しました。";
        return false;
    }

    std::vector<BYTE> buf(64 * 1024);
    bool readOk = true;
    for (;;) {
        DWORD read = 0;
        if (!ReadFile(hFile, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr)) {
            readOk = false;
            break;
        }
        if (read == 0) break;
        if (!BCRYPT_SUCCESS(BCryptHashData(hHash, buf.data(), read, 0))) {
            readOk = false;
            break;
        }
    }

    if (readOk && BCRYPT_SUCCESS(BCryptFinishHash(hHash, digest.data(), hashLen, 0))) {
        static const wchar_t kHex[] = L"0123456789abcdef";
        outHex.reserve(digest.size() * 2);
        for (UCHAR b : digest) {
            outHex.push_back(kHex[(b >> 4) & 0xF]);
            outHex.push_back(kHex[b & 0xF]);
        }
    } else {
        outErr = L"SHA-256 の計算に失敗しました。";
        readOk = false;
    }

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);
    CloseHandle(hFile);
    return readOk;
}

bool DownloadFileWithProgress(
    const std::wstring& url,
    const std::wstring& destPath,
    bool verifyPeHeader,
    const std::wstring& expectedSha256,
    const DownloadProgressFn& onProgress,
    std::atomic<bool>* cancelFlag,
    std::wstring& outErr) {
    std::wstring tmpPath = destPath + L".download.tmp";

    HANDLE hFile = CreateFileW(
        tmpPath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        outErr = L"一時ファイルの作成に失敗しました (エラーコード: " + std::to_wstring(GetLastError()) + L")";
        return false;
    }

    uint64_t totalWritten = 0;
    bool ok = HttpGetToSink(
        url,
        kMaxDownloadBytes,
        [&](const BYTE* data, DWORD len) {
            DWORD written = 0;
            if (!WriteFile(hFile, data, len, &written, nullptr) || written != len) {
                return false;
            }
            totalWritten += written;
            return true;
        },
        onProgress,
        cancelFlag,
        outErr);

    CloseHandle(hFile);

    if (!ok) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }

    if (totalWritten == 0) {
        DeleteFileW(tmpPath.c_str());
        outErr = L"ダウンロードされたファイルが空です。";
        return false;
    }

    if (verifyPeHeader && !CheckPeHeader(tmpPath)) {
        DeleteFileW(tmpPath.c_str());
        outErr = L"ダウンロードされたファイルは有効な Windows DLL (PE 形式) ではありません。\nURL が正しいか確認してください。";
        return false;
    }

    std::wstring wantHash = ToLowerW(TrimW(expectedSha256));
    if (!wantHash.empty()) {
        std::wstring actualHash;
        std::wstring hashErr;
        if (!ComputeFileSha256Hex(tmpPath, actualHash, hashErr)) {
            DeleteFileW(tmpPath.c_str());
            outErr = hashErr;
            return false;
        }
        if (actualHash != wantHash) {
            DeleteFileW(tmpPath.c_str());
            outErr = L"SHA-256 チェックサムが一致しません。\n期待値: " + wantHash + L"\n実際値: " + actualHash;
            return false;
        }
    }

    if (!MoveFileExW(tmpPath.c_str(), destPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DWORD err = GetLastError();
        DeleteFileW(tmpPath.c_str());
        outErr = L"DLL の配置に失敗しました (エラーコード: " + std::to_wstring(err) +
                 L")。\nMinecraft Education が起動中の場合は一度終了してからお試しください。";
        return false;
    }

    return true;
}

bool IsSafeDllFileName(const std::wstring& fileName) {
    if (fileName.empty()) return false;
    if (fileName.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) return false;
    if (fileName.find(L"..") != std::wstring::npos) return false;
    if (fileName.size() < 5) return false;
    std::wstring lower = ToLowerW(fileName);
    return lower.substr(lower.size() - 4) == L".dll";
}

std::wstring ExtractFileNameFromUrl(const std::wstring& url) {
    size_t qPos = url.find_first_of(L"?#");
    std::wstring clean = (qPos != std::wstring::npos) ? url.substr(0, qPos) : url;
    size_t slash = clean.find_last_of(L"/\\");
    if (slash == std::wstring::npos || slash + 1 >= clean.size()) return {};
    return clean.substr(slash + 1);
}

int CompareVersions(const std::wstring& a, const std::wstring& b) {
    if (a == b) return 0;
    auto pa = ParseVersionParts(a);
    auto pb = ParseVersionParts(b);
    if (pa.empty() || pb.empty()) {
        return _wcsicmp(a.c_str(), b.c_str());
    }
    size_t n = std::max(pa.size(), pb.size());
    for (size_t i = 0; i < n; ++i) {
        int va = (i < pa.size()) ? pa[i] : 0;
        int vb = (i < pb.size()) ? pb[i] : 0;
        if (va < vb) return -1;
        if (va > vb) return 1;
    }
    return 0;
}

std::wstring FormatByteSize(uint64_t bytes) {
    wchar_t buf[64]{};
    if (bytes < 1024ull) {
        std::swprintf(buf, _countof(buf), L"%llu B", static_cast<unsigned long long>(bytes));
    } else if (bytes < 1024ull * 1024ull) {
        std::swprintf(buf, _countof(buf), L"%.1f KB", static_cast<double>(bytes) / 1024.0);
    } else {
        std::swprintf(buf, _countof(buf), L"%.2f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    }
    return buf;
}

bool CheckForSelfUpdate(
    const std::wstring& ownerRepo,
    const std::wstring& currentVersion,
    SelfUpdateInfo& outInfo,
    std::wstring& outErr) {
    outInfo = {};
    std::wstring apiUrl = L"https://api.github.com/repos/" + ownerRepo + L"/releases/latest";

    std::string body;
    bool ok = HttpGetToSink(
        apiUrl,
        2u * 1024u * 1024u,
        [&](const BYTE* data, DWORD len) {
            body.append(reinterpret_cast<const char*>(data), len);
            return true;
        },
        nullptr,
        nullptr,
        outErr);
    if (!ok) {
        return false;
    }

    json::Value root;
    std::string parseErr;
    if (!json::Parse(body, root, parseErr) || !root.IsObject()) {
        outErr = L"リリース情報の解析に失敗しました。";
        return false;
    }

    std::wstring tag = TrimW(Utf8ToWide(root.GetString("tag_name", "")));
    if (tag.empty()) {
        outErr = L"最新リリースのタグが見つかりませんでした。";
        return false;
    }

    outInfo.latestVersion = tag;
    outInfo.releaseUrl = TrimW(Utf8ToWide(root.GetString("html_url", "")));
    outInfo.releaseNotes = Utf8ToWide(root.GetString("body", ""));

    if (const json::Value* assets = root.Get("assets"); assets && assets->IsArray()) {
        for (const auto& a : assets->arrVal) {
            if (!a.IsObject()) continue;
            std::wstring name = TrimW(Utf8ToWide(a.GetString("name", "")));
            std::wstring nameLower = ToLowerW(name);
            if (nameLower.size() > 4 && nameLower.substr(nameLower.size() - 4) == L".zip") {
                outInfo.assetName = name;
                outInfo.downloadUrl = TrimW(Utf8ToWide(a.GetString("browser_download_url", "")));
                int64_t sz = a.GetInt("size", 0);
                outInfo.assetSize = (sz > 0) ? static_cast<uint64_t>(sz) : 0;
                break;
            }
        }
    }

    outInfo.updateAvailable = (CompareVersions(currentVersion, outInfo.latestVersion) < 0);
    return true;
}

bool IsValidZipFile(const std::wstring& filePath) {
    HANDLE hFile = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;
    BYTE magic[2]{};
    DWORD read = 0;
    BOOL ok = ReadFile(hFile, magic, 2, &read, nullptr);
    CloseHandle(hFile);
    return ok && read == 2 && magic[0] == 'P' && magic[1] == 'K';
}

namespace {

std::wstring EscapePsSingleQuote(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 8);
    for (wchar_t c : s) {
        if (c == L'\'') out += L"''";
        else out.push_back(c);
    }
    return out;
}

std::string WideToUtf8Local(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
    return out;
}

} // namespace

bool LaunchSelfUpdaterFromZip(
    const std::wstring& zipPath,
    const std::wstring& installDir,
    DWORD currentPid,
    std::wstring& outErr) {
    wchar_t tempDirBuf[MAX_PATH * 2]{};
    DWORD tlen = GetTempPathW(static_cast<DWORD>(_countof(tempDirBuf)), tempDirBuf);
    if (tlen == 0 || tlen >= _countof(tempDirBuf)) {
        outErr = L"一時フォルダの取得に失敗しました。";
        return false;
    }
    std::wstring tempDir(tempDirBuf, tlen);
    std::wstring scriptPath = tempDir + L"edudll_apply_update.ps1";
    std::wstring extractDir = tempDir + L"edudll_update_extract";

    std::wstring script;
    script += L"$ErrorActionPreference = 'Stop'\r\n";
    script += L"$targetPid = " + std::to_wstring(currentPid) + L"\r\n";
    script += L"$zipPath = '" + EscapePsSingleQuote(zipPath) + L"'\r\n";
    script += L"$extractDir = '" + EscapePsSingleQuote(extractDir) + L"'\r\n";
    script += L"$installDir = '" + EscapePsSingleQuote(installDir) + L"'\r\n";
    script += L"for ($i = 0; $i -lt 40; $i++) {\r\n";
    script += L"    if (-not (Get-Process -Id $targetPid -ErrorAction SilentlyContinue)) { break }\r\n";
    script += L"    Start-Sleep -Milliseconds 250\r\n";
    script += L"}\r\n";
    script += L"Start-Sleep -Milliseconds 300\r\n";
    script += L"if (Test-Path $extractDir) { Remove-Item -Recurse -Force $extractDir }\r\n";
    script += L"Expand-Archive -Path $zipPath -DestinationPath $extractDir -Force\r\n";
    script += L"$srcRoot = $extractDir\r\n";
    script += L"$entries = @(Get-ChildItem -Path $extractDir)\r\n";
    script += L"if ($entries.Count -eq 1 -and $entries[0].PSIsContainer) { $srcRoot = $entries[0].FullName }\r\n";
    script += L"Get-ChildItem -Path $srcRoot -Recurse -File | ForEach-Object {\r\n";
    script += L"    $rel = $_.FullName.Substring($srcRoot.Length).TrimStart('\\')\r\n";
    script += L"    $relLower = $rel.ToLowerInvariant()\r\n";
    script += L"    # Preserve user config.ini and mods/ contents\r\n";
    script += L"    if ($relLower -eq 'config.ini' -and (Test-Path (Join-Path $installDir 'config.ini'))) { return }\r\n";
    script += L"    if ($relLower.StartsWith('mods\\')) { return }\r\n";
    script += L"    $dst = Join-Path $installDir $rel\r\n";
    script += L"    $dstDir = Split-Path -Parent $dst\r\n";
    script += L"    if (-not (Test-Path $dstDir)) { New-Item -ItemType Directory -Path $dstDir -Force | Out-Null }\r\n";
    script += L"    Copy-Item -Path $_.FullName -Destination $dst -Force\r\n";
    script += L"}\r\n";
    script += L"Remove-Item -Recurse -Force $extractDir -ErrorAction SilentlyContinue\r\n";
    script += L"Remove-Item -Force $zipPath -ErrorAction SilentlyContinue\r\n";
    script += L"$optExe = Join-Path $installDir 'option.exe'\r\n";
    script += L"if (Test-Path $optExe) { Start-Process -FilePath $optExe -WorkingDirectory $installDir }\r\n";
    script += L"Remove-Item -Force $MyInvocation.MyCommand.Path -ErrorAction SilentlyContinue\r\n";

    std::ofstream ofs(scriptPath, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        outErr = L"アップデータスクリプトの作成に失敗しました。";
        return false;
    }
    // Write UTF-8 BOM so Windows PowerShell 5.1 reads UTF-8 paths cleanly
    const unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
    ofs.write(reinterpret_cast<const char*>(bom), 3);
    std::string utf8 = WideToUtf8Local(script);
    ofs.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    ofs.close();

    std::wstring args = L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + scriptPath + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring cmdLine = L"powershell.exe " + args;
    BOOL ok = CreateProcessW(
        nullptr,
        cmdLine.data(),
        nullptr,
        nullptr,
        FALSE,
        CREATE_NO_WINDOW | DETACHED_PROCESS,
        nullptr,
        tempDir.c_str(),
        &si,
        &pi);
    if (!ok) {
        outErr = L"アップデータの起動に失敗しました (エラーコード: " + std::to_wstring(GetLastError()) + L")";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

} // namespace edudll
