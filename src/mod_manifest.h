#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace edudll {

struct ManifestModEntry {
    std::wstring id;
    std::wstring name;
    std::wstring version;          // Empty until resolved from GitHub Releases (when repo is set)
    std::wstring author;
    std::wstring description;
    std::wstring category;
    std::wstring repo;             // Optional GitHub "owner/repo" for dynamic latest release lookup
    std::wstring fileName;
    std::wstring downloadUrl;
    std::wstring homepage;
    std::wstring sha256;           // Optional lowercase hex SHA-256
    uint64_t sizeBytes = 0;
    bool versionResolved = false;  // True once latest release info was fetched from GitHub API
    std::vector<std::wstring> tags;
};

struct ModManifest {
    int schemaVersion = 1;
    std::wstring name;
    std::wstring updatedAt;
    std::wstring source; // Local path or remote URL
    bool isRemote = false;
    std::vector<ManifestModEntry> mods;
};

struct DownloadProgress {
    uint64_t bytesDownloaded = 0;
    uint64_t totalBytes = 0; // 0 if unknown
};

using DownloadProgressFn = std::function<void(const DownloadProgress&)>;

// Load manifest from a local UTF-8 JSON file.
bool LoadManifestFromFile(const std::wstring& filePath, ModManifest& outManifest, std::wstring& outErr);

// Fetch and parse manifest from an HTTP/HTTPS URL using WinHTTP.
bool LoadManifestFromUrl(const std::wstring& url, ModManifest& outManifest, std::wstring& outErr);

// Resolve latest version, downloadUrl, and sizeBytes from GitHub Releases API
// for every entry in manifest that specifies a "repo" ("owner/repo").
void ResolveManifestLatestReleases(ModManifest& manifest, std::atomic<bool>* cancelFlag = nullptr);

// Download a DLL (or arbitrary file) from an HTTP/HTTPS URL to destPath atomically.
// If verifyPeHeader is true, validates that the downloaded file starts with "MZ".
// If expectedSha256 is non-empty, verifies SHA-256 checksum (case-insensitive hex).
bool DownloadFileWithProgress(
    const std::wstring& url,
    const std::wstring& destPath,
    bool verifyPeHeader,
    const std::wstring& expectedSha256,
    const DownloadProgressFn& onProgress,
    std::atomic<bool>* cancelFlag,
    std::wstring& outErr);

// Compute lowercase hex SHA-256 of a local file using Windows BCrypt.
bool ComputeFileSha256Hex(const std::wstring& filePath, std::wstring& outHex, std::wstring& outErr);

// Returns true if fileName is a safe single filename (no directory separators, no "..", ends with .dll).
bool IsSafeDllFileName(const std::wstring& fileName);

// Extract filename from an HTTP/HTTPS URL (falls back to empty string).
std::wstring ExtractFileNameFromUrl(const std::wstring& url);

// Compare semantic-like version strings (e.g. "1.0.0" vs "1.2.0").
// Returns -1 if a < b, 0 if equal/incomparable-same, +1 if a > b.
int CompareVersions(const std::wstring& a, const std::wstring& b);

// Format byte count into a human-readable string (B / KB / MB).
std::wstring FormatByteSize(uint64_t bytes);

// Self-update via GitHub Releases
struct SelfUpdateInfo {
    bool updateAvailable = false;
    std::wstring latestVersion;
    std::wstring releaseUrl;
    std::wstring downloadUrl;
    std::wstring assetName;
    uint64_t assetSize = 0;
    std::wstring releaseNotes;
};

// Queries GitHub Releases latest endpoint (with redirect fallback on rate-limit)
// and compares against currentVersion.
bool CheckForSelfUpdate(
    const std::wstring& ownerRepo,
    const std::wstring& currentVersion,
    SelfUpdateInfo& outInfo,
    std::wstring& outErr,
    std::atomic<bool>* cancelFlag = nullptr);

// Verifies the file begins with ZIP magic bytes ("PK").
bool IsValidZipFile(const std::wstring& filePath);

// Copies option.exe to %TEMP% and launches it in --apply-update mode so it waits for
// currentPid to exit, extracts zipPath (via tar.exe with PowerShell fallback),
// copies updated files into installDir (preserving config.ini & mods/) with retries,
// and relaunches option.exe.
bool LaunchSelfUpdaterFromZip(
    const std::wstring& zipPath,
    const std::wstring& installDir,
    DWORD currentPid,
    std::wstring& outErr);

// Executes the --apply-update worker inside the temporary updater copy of option.exe.
int RunSelfUpdateApplier(DWORD parentPid, const std::wstring& zipPath, const std::wstring& installDir);

} // namespace edudll
