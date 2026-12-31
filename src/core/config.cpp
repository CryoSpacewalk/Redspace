#include "core/config.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <random>
#include <string>

#include "core/console.h"
#include "core/hotkeys.h"
#include "features/state.h"

Config g_config;

namespace {

namespace fs = std::filesystem;

constexpr bool kEnableCidReverser = false;

std::string WideToAnsi(const std::wstring& ws) {
    if (ws.empty()) return {};
    const int n = WideCharToMultiByte(CP_ACP, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_ACP, 0, ws.c_str(), -1, out.data(), n, nullptr, nullptr);
    return out;
}

std::string ExeDir() {
    char p[MAX_PATH]{};
    GetModuleFileNameA(nullptr, p, MAX_PATH);
    const std::string s(p);
    const auto pos = s.find_last_of("\\/");
    return pos == std::string::npos ? s : s.substr(0, pos);
}

bool FileExists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec);
}

bool CanWriteExistingFile(const fs::path& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

bool CanWriteInDirectory(const fs::path& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return false;

    const fs::path probe = dir / L".redspace_write_probe";
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

bool CanUseConfigPath(const fs::path& filePath) {
    if (FileExists(filePath)) return CanWriteExistingFile(filePath);
    return CanWriteInDirectory(filePath.parent_path());
}

std::string KnownFolderPath(REFKNOWNFOLDERID folderId) {
    PWSTR raw = nullptr;
    if (FAILED(SHGetKnownFolderPath(folderId, KF_FLAG_CREATE, nullptr, &raw)) || !raw)
        return {};
    const std::string result = WideToAnsi(raw);
    CoTaskMemFree(raw);
    return result;
}

// Read-only lookup of BYOND's own configured userpath (HKCU\Software\Dantom\BYOND), if present.
std::string ByondUserDirFromRegistry() {
    HKEY k = nullptr;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Dantom\\BYOND", 0, KEY_READ, &k) != ERROR_SUCCESS)
        return {};
    char raw[MAX_PATH]{};
    DWORD n = sizeof(raw) - 1;
    const LONG rc = RegQueryValueExA(k, "userpath", nullptr, nullptr, reinterpret_cast<LPBYTE>(raw), &n);
    RegCloseKey(k);
    if (rc != ERROR_SUCCESS || raw[0] == '\0') return {};

    char expanded[MAX_PATH]{};
    if (ExpandEnvironmentStringsA(raw, expanded, MAX_PATH) == 0) return {};
    std::string p(expanded);
    while (!p.empty() && (p.back() == '\\' || p.back() == '/')) p.pop_back();
    return p;
}

std::string ByondDocumentsDir() {
    if (std::string regDir = ByondUserDirFromRegistry(); !regDir.empty())
        return regDir;
    const std::string docs = KnownFolderPath(FOLDERID_Documents);
    return docs.empty() ? std::string{} : (docs + "\\BYOND");
}

std::string AppDataConfigDir() {
    const std::string appData = KnownFolderPath(FOLDERID_RoamingAppData);
    return appData.empty() ? std::string{} : (appData + "\\Redspace");
}

std::string ReadIniString(const std::string& sec, const std::string& key, const std::string& dflt,
                          const std::string& file) {
    char buf[256]{};
    GetPrivateProfileStringA(sec.c_str(), key.c_str(), dflt.c_str(), buf, sizeof(buf), file.c_str());
    return std::string(buf);
}

template <size_t N>
void CopyTruncated(char (&dst)[N], const char* src) {
    if (!src) {
        dst[0] = '\0';
        return;
    }
    strncpy_s(dst, N, src, _TRUNCATE);
}

[[maybe_unused]] bool ReverseCid(const unsigned int* table, unsigned long target, unsigned long* found) {
    if (GetKeyState(VK_F12) & 0x8000) return false;
    for (unsigned n = 0; n != ~0u; ++n) {
        unsigned crc = 0xFFFFFFFFu;
        for (int i = 0; i < 32; ++i)
            crc = (crc << 8) ^ table[(crc >> 24) ^ static_cast<unsigned char>(i < 8 ? "0123456789abcdef"[(n >> (4 * i)) & 0xF] : '0')];
        if (crc == target) {
            *found = n;
            return true;
        }
    }
    return false;
}

} // namespace

std::string GenerateRandomMd5Hash() {
    std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<unsigned> dist;
    char buf[0x21]{};
    std::snprintf(buf, sizeof(buf), "%08x%08x%08x%08x", dist(rng), dist(rng), dist(rng), dist(rng));
    return std::string(buf);
}

bool IsValidMd5Hash(const char* s) {
    if (!s) return false;
    size_t len = 0;
    while (s[len] != '\0') {
        if (len >= 32 || !std::isxdigit(static_cast<unsigned char>(s[len])))
            return false;
        ++len;
    }
    return len == 32;
}

unsigned ComputeCidFromHash(const char* hash32) {
    if (!hash32) return 0;
    unsigned crc = 0xFFFFFFFFu;
    for (int i = 0; i < 32 && hash32[i] != '\0'; ++i)
        crc = (crc << 8) ^ g_cidTable16[(crc >> 24) ^ static_cast<unsigned char>(hash32[i])];
    return crc;
}

bool SetSpooferHash(const char* hash32, bool persist) {
    if (!IsValidMd5Hash(hash32)) return false;
    char lowered[0x21]{};
    for (int i = 0; i < 32; ++i)
        lowered[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(hash32[i])));
    lowered[32] = '\0';

    CopyTruncated(g_activeHashStr, lowered);
    if (persist)
        g_config.Set("md5-hash", lowered);
    return true;
}

void Config::InitDefaults() {
    const std::string fresh = GenerateRandomMd5Hash();
    CopyTruncated(hashBuf, fresh.c_str());

    defs.clear();
    defs["cfg-ver"]                    = "2";
    defs["spoofer-enabled"]            = "1";
    defs["cheat-enabled"]              = "1";
    defs["md5-hash"]                   = hashBuf;
    defs["randomize-hash-each-launch"] = "0";
    defs["autoinject-ui"]              = "1";
    defs["font-size"]                  = "1.0";
    defs["safeguard"]                  = "0";
    defs["alive-only"]                 = "1";
    defs["sort-mobs"]                  = "1";
    defs["aimbot-radius"]              = "1";
    defs["highlight-aimbot"]           = "1";
    defs["autoclicker-delay"]          = "250";
    defs["hold-lmb-autoclick"]         = "0";
    defs["require-target"]             = "0";
    defs["hold-mouse45-aimbot"]        = "0";
    defs["target-select"]              = "1";
    defs["alt-lmb-select"]             = "0";
    defs["uncloak-mobs"]               = "0";
    defs["highlight-friends"]          = "1";

    if constexpr (kEnableCidReverser) {
        defs["target-cid"]  = "0";
        defs["cached-hash"] = "";
    }
}

void Config::WriteDefaults() const {
    if (path.empty()) return;
    for (const auto& [key, value] : defs)
        WritePrivateProfileStringA(section.c_str(), key.c_str(), value.c_str(), path.c_str());
}

void Config::FillMissing() {
    if (path.empty()) return;
    for (const auto& [key, value] : defs) {
        if (ReadIniString(section, key, "undefined", path) == "undefined") {
            Log("%s [Config] Writing default key %s=%s", key.c_str(), value.c_str());
            WritePrivateProfileStringA(section.c_str(), key.c_str(), value.c_str(), path.c_str());
        }
    }
}

void Config::MigrateOldSpoofSection() {
    Log("%s [Config] Migrating legacy [spoof] section");
    auto migrate = [&](const char* key, const char* dflt, DWORD cap) {
        char buf[0x40]{};
        GetPrivateProfileStringA("spoof", key, dflt, buf, cap, path.c_str());
        vals[key] = buf;
        WritePrivateProfileStringA(section.c_str(), key, buf, path.c_str());
    };
    migrate("spoofer-enabled", "1", 2);
    migrate("md5-hash", "", 0x21);
    if constexpr (kEnableCidReverser) {
        migrate("target-cid", "", 0xb);
        migrate("cached-hash", "", 0x21);
    }

    WritePrivateProfileStringA("spoof", nullptr, nullptr, path.c_str());
    WritePrivateProfileStringA("dei", nullptr, nullptr, path.c_str());
}

void Config::Load() {
    InitDefaults();
    path.clear();

    constexpr const char* kLegacyFileNames[] = { "byondred.ini", "hourai.ini" };
    const fs::path exeDir(ExeDir());
    const fs::path exeIni = exeDir / fileName;
    fs::path legacyReadOnlyIni;

    // 1. Portable BYOND override: use <dreamseeker dir>\redspace.ini only if it already exists AND is writable.
    if (FileExists(exeIni)) {
        if (CanWriteExistingFile(exeIni)) {
            path = exeIni.string();
            Log("%s [Config] Using portable config: %s", path.c_str());
        } else {
            legacyReadOnlyIni = exeIni;
            Log("%s [Config] %s is read-only; will use user config directory", exeIni.string().c_str());
        }
    } else {
        for (const char* legacyName : kLegacyFileNames) {
            const fs::path exeLegacy = exeDir / legacyName;
            if (!FileExists(exeLegacy)) continue;
            if (CanWriteInDirectory(exeDir)) {
                path = exeIni.string();
                legacyReadOnlyIni = exeLegacy;
                Log("%s [Config] Migrating portable %s to %s", exeLegacy.string().c_str(), path.c_str());
            } else {
                legacyReadOnlyIni = exeLegacy;
                Log("%s [Config] %s is read-only; will migrate to user config directory", exeLegacy.string().c_str());
            }
            break;
        }
    }

    // 2. Primary user location: Documents\BYOND\redspace.ini (no registry writes).
    if (path.empty()) {
        if (const std::string byondDir = ByondDocumentsDir(); !byondDir.empty()) {
            const fs::path candidate = fs::path(byondDir) / fileName;
            if (CanUseConfigPath(candidate)) {
                path = candidate.string();
                Log("%s [Config] Using user config: %s", path.c_str());
            }
        }
    }

    // 3. Final fallback: %APPDATA%\Redspace\redspace.ini.
    if (path.empty()) {
        if (const std::string appDir = AppDataConfigDir(); !appDir.empty()) {
            const fs::path candidate = fs::path(appDir) / fileName;
            if (CanUseConfigPath(candidate)) {
                path = candidate.string();
                Log("%s [Config] Using AppData fallback config: %s", path.c_str());
            }
        }
    }

    if (path.empty()) {
        Log("%s [error] Could not find a writable config location; using in-memory defaults");
        vals = defs;
        return;
    }

    // Auto-migrate an existing legacy byondred.ini / hourai.ini (or read-only BYOND\bin config) on first run.
    if (!FileExists(path)) {
        fs::path migrationSrc;
        for (const char* legacyName : kLegacyFileNames) {
            const fs::path sameDirLegacy = fs::path(path).parent_path() / legacyName;
            if (FileExists(sameDirLegacy)) {
                migrationSrc = sameDirLegacy;
                break;
            }
        }
        if (migrationSrc.empty() && !legacyReadOnlyIni.empty() && FileExists(legacyReadOnlyIni)) {
            migrationSrc = legacyReadOnlyIni;
        }
        if (!migrationSrc.empty()) {
            std::error_code ec;
            fs::copy_file(migrationSrc, path, fs::copy_options::skip_existing, ec);
            if (!ec)
                Log("%s [Config] Migrated legacy config from %s to %s", migrationSrc.string().c_str(), path.c_str());
        }
    }

    if (!FileExists(path)) {
        Log("%s [Config] Creating new config at %s", path.c_str());
        WriteDefaults();
    }

    char tmp[8]{};
    if (GetPrivateProfileSectionA("spoof", tmp, sizeof(tmp), path.c_str()) != 0)
        MigrateOldSpoofSection();

    vals.clear();
    for (const auto& [k, v] : defs) {
        vals[k] = ReadIniString(section, k, v, path);
        Log("%s [Config] %s = %s", k.c_str(), vals[k].c_str());
    }

    // Upgrade cfg-ver from v1 -> v2 once new defaults are populated.
    if (vals["cfg-ver"] != "2") {
        Set("cfg-ver", "2");
    }
    FillMissing();
}

std::string Config::Get(const std::string& k, const std::string& dflt) {
    const auto it = vals.find(k);
    return it != vals.end() ? it->second : dflt;
}

int Config::GetInt(const std::string& k, int dflt) {
    const std::string v = Get(k, {});
    if (v.empty()) return dflt;
    try {
        return std::stoi(v);
    } catch (...) {
        return dflt;
    }
}

unsigned long Config::GetULong(const std::string& k, unsigned long dflt) {
    const std::string v = Get(k, {});
    if (v.empty()) return dflt;
    try {
        return std::stoul(v);
    } catch (...) {
        return dflt;
    }
}

float Config::GetFloat(const std::string& k, float dflt) {
    const std::string v = Get(k, {});
    if (v.empty()) return dflt;
    try {
        return std::stof(v);
    } catch (...) {
        return dflt;
    }
}

bool Config::GetBool(const std::string& k, bool dflt) {
    const std::string v = Get(k, {});
    if (v.empty()) return dflt;
    return v != "0";
}

void Config::Set(const std::string& k, const std::string& v) {
    vals[k] = v;
    if (path.empty()) return;
    WritePrivateProfileStringA(section.c_str(), k.c_str(), v.c_str(), path.c_str());
}

void Config::SetBool(const std::string& k, bool v) {
    Set(k, v ? "1" : "0");
}

void Config::SetInt(const std::string& k, int v) {
    Set(k, std::to_string(v));
}

void Config::SetFloat(const std::string& k, float v) {
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%.2f", v);
    Set(k, buf);
}

void ResetSettingsToDefaults() {
    g_safeguard           = false;
    g_aliveOnly           = true;
    g_sortMobsByIdFlag    = true;
    g_redirectRadius      = 1;
    g_hlAimbotEnabled     = true;
    g_clickDelayMs        = 250;
    g_holdPrimaryEnabled  = false;
    g_needTarget          = false;
    g_holdSideMouseReq    = false;
    g_targetSelectEnabled = true;
    g_altLmbSelectEnabled = false;
    g_disableCloak        = false;
    g_hlFriends           = true;
    g_fontScale           = 1.0f;
    g_uiAutoStart         = true;
    g_cheatEnabled        = true;

    g_config.SetBool("safeguard", g_safeguard);
    g_config.SetBool("alive-only", g_aliveOnly);
    g_config.SetBool("sort-mobs", g_sortMobsByIdFlag);
    g_config.SetInt("aimbot-radius", g_redirectRadius);
    g_config.SetBool("highlight-aimbot", g_hlAimbotEnabled);
    g_config.SetInt("autoclicker-delay", g_clickDelayMs);
    g_config.SetBool("hold-lmb-autoclick", g_holdPrimaryEnabled);
    g_config.SetBool("require-target", g_needTarget);
    g_config.SetBool("hold-mouse45-aimbot", g_holdSideMouseReq);
    g_config.SetBool("target-select", g_targetSelectEnabled);
    g_config.SetBool("alt-lmb-select", g_altLmbSelectEnabled);
    g_config.SetBool("uncloak-mobs", g_disableCloak);
    g_config.SetBool("highlight-friends", g_hlFriends);
    g_config.SetFloat("font-size", g_fontScale);
    g_config.SetBool("autoinject-ui", g_uiAutoStart);
    g_config.SetBool("cheat-enabled", g_cheatEnabled);
}

void OpenConfigFile() {
    if (g_config.path.empty()) return;
    ShellExecuteA(nullptr, "open", g_config.path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void OpenConfigFolder() {
    if (g_config.path.empty()) return;
    const fs::path folder = fs::path(g_config.path).parent_path();
    ShellExecuteA(nullptr, "open", folder.string().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void LoadConfig() {
    Log("%s Loading config");
    g_config.Load();

    g_cheatEnabled            = g_config.GetBool("cheat-enabled", true);
    g_enableSpoof             = g_config.GetBool("spoofer-enabled", true);
    g_randomizeHashEachLaunch = g_config.GetBool("randomize-hash-each-launch", false);
    g_uiAutoStart             = g_config.GetBool("autoinject-ui", true);

    g_safeguard           = g_config.GetBool("safeguard", false);
    g_aliveOnly           = g_config.GetBool("alive-only", true);
    g_sortMobsByIdFlag    = g_config.GetBool("sort-mobs", true);
    g_redirectRadius      = std::clamp(g_config.GetInt("aimbot-radius", 1), 0, 7);
    g_hlAimbotEnabled     = g_config.GetBool("highlight-aimbot", true);
    g_clickDelayMs        = std::clamp(g_config.GetInt("autoclicker-delay", 250), 50, 1500);
    g_holdPrimaryEnabled  = g_config.GetBool("hold-lmb-autoclick", false);
    g_needTarget          = g_config.GetBool("require-target", false);
    g_holdSideMouseReq    = g_config.GetBool("hold-mouse45-aimbot", false);
    g_targetSelectEnabled = g_config.GetBool("target-select", true);
    g_altLmbSelectEnabled = g_config.GetBool("alt-lmb-select", false);
    g_disableCloak        = g_config.GetBool("uncloak-mobs", false);
    g_hlFriends           = g_config.GetBool("highlight-friends", true);

    const float rawFontScale = g_config.GetFloat("font-size", 1.0f);
    g_fontScale = std::isfinite(rawFontScale) ? std::clamp(rawFontScale, 0.5f, 4.0f) : 1.0f;

    // Backwards-compatible handling of legacy md5-hash values ("0" = randomize every launch, "1" = generate & save).
    const std::string savedHash = g_config.Get("md5-hash", {});
    if (savedHash == "0") {
        g_randomizeHashEachLaunch = true;
        g_config.SetBool("randomize-hash-each-launch", true);
        g_config.Set("md5-hash", g_config.hashBuf);
        CopyTruncated(g_activeHashStr, g_config.hashBuf);
    } else if (savedHash == "1" || !IsValidMd5Hash(savedHash.c_str())) {
        Log("%s Generating and saving fresh MD5 hash: %s", g_config.hashBuf);
        g_config.Set("md5-hash", g_config.hashBuf);
        CopyTruncated(g_activeHashStr, g_config.hashBuf);
    } else if (g_randomizeHashEachLaunch) {
        CopyTruncated(g_activeHashStr, g_config.hashBuf);
    } else {
        SetSpooferHash(savedHash.c_str(), false);
    }

    if constexpr (kEnableCidReverser) {
        const unsigned long targetCid = g_config.GetULong("target-cid", 0);
        g_spoofTargetCidCfg = targetCid;
        ReverseCid(g_cidTableWide, g_spoofTargetCidCfg, &g_savedCid);
        CopyTruncated(g_cachedHashHex, g_config.Get("cached-hash", {}).c_str());
    }

    CreateDefaultHotkeys(g_config.path.c_str());

    if (g_activeHashStr[0] != '\0')
        Log("%s Current hash: %s ; corresponds to CID: %u", g_activeHashStr, ComputeCidFromHash(g_activeHashStr));
    Log("%s Config Initialized");
}
