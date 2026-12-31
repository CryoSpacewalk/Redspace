// Self-contained Redspace installer and DreamSeeker PE import patcher.
// Based on DSPatcher (Lyut/BYONDHook, MIT) using Team AT4RE's PEFile class.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "PEFile.h"
#include "resource.h"

namespace fs = std::filesystem;

namespace {

constexpr const char*    kDllName       = "redspace.dll";
constexpr const wchar_t* kDllNameW      = L"redspace.dll";
constexpr const char*    kLegacyDlls[]  = { "byondred.dll", "hourai.dll" };
constexpr const wchar_t* kLegacyDllsW[] = { L"byondred.dll", L"hourai.dll" };
// Must match the 32-bit stdcall export in src/dllmain.cpp (`ExportFunc`).
constexpr const char*    kExportFunc    = "_ExportFunc@0";
constexpr const char*    kPatchSection  = ".dspatch";
constexpr WORD           kMinByondMajor = 516;
constexpr WORD           kMinByondBuild = 1667;

struct ByondVersion {
    WORD major = 0;
    WORD build = 0;
    bool valid = false;
};

// dreamseeker.exe stores its BYOND version in VS_FIXEDFILEINFO as 5.0.<major>.<build> (e.g. 5.0.516.1689).
ByondVersion ReadByondVersion(const fs::path& exePath) {
    ByondVersion out{};
    DWORD handle = 0;
    const DWORD size = GetFileVersionInfoSizeW(exePath.c_str(), &handle);
    if (size == 0) {
        return out;
    }

    std::vector<BYTE> buf(size);
    if (!GetFileVersionInfoW(exePath.c_str(), 0, size, buf.data())) {
        return out;
    }

    void* fixedPtr = nullptr;
    UINT fixedLen = 0;
    if (!VerQueryValueW(buf.data(), L"\\", &fixedPtr, &fixedLen) ||
        !fixedPtr || fixedLen < sizeof(VS_FIXEDFILEINFO)) {
        return out;
    }

    const auto* info = static_cast<const VS_FIXEDFILEINFO*>(fixedPtr);
    if (info->dwSignature != VS_FFI_SIGNATURE) {
        return out;
    }

    const WORD v1 = HIWORD(info->dwFileVersionMS);
    const WORD v2 = LOWORD(info->dwFileVersionMS);
    const WORD v3 = HIWORD(info->dwFileVersionLS);
    const WORD v4 = LOWORD(info->dwFileVersionLS);
    if (v1 == 5 && v2 == 0 && v3 >= 500) {
        out.major = v3;
        out.build = v4;
        out.valid = true;
    }
    return out;
}

bool IsSupportedByondVersion(const ByondVersion& ver) {
    return ver.major > kMinByondMajor ||
           (ver.major == kMinByondMajor && ver.build >= kMinByondBuild);
}

const wchar_t* FindLegacyImport(const PEFile& pe) {
    for (size_t i = 0; i < std::size(kLegacyDlls); ++i) {
        if (pe.hasImport(kLegacyDlls[i])) {
            return kLegacyDllsW[i];
        }
    }
    return nullptr;
}

bool IsOwnConsole() {
    DWORD pids[2]{};
    return GetConsoleProcessList(pids, 2) <= 1;
}

void WaitIfInteractive(bool noPause) {
    if (noPause || !IsOwnConsole()) {
        return;
    }
    std::wprintf(L"\nPress Enter to exit...");
    std::fflush(stdout);
    std::wstring dummy;
    std::getline(std::wcin, dummy);
}

bool IsProcessRunning(const wchar_t* exeName) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return false;
    }

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snap, &entry)) {
        do {
            if (_wcsicmp(entry.szExeFile, exeName) == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &entry));
    }

    CloseHandle(snap);
    return found;
}

bool EnsureDreamSeekerClosed(bool interactive) {
    while (IsProcessRunning(L"dreamseeker.exe")) {
        std::wprintf(L"\ndreamseeker.exe is currently running. Please close BYOND/DreamSeeker first.\n");
        if (!interactive) {
            return false;
        }
        std::wprintf(L"Press Enter to retry, or type 'q' then Enter to cancel: ");
        std::fflush(stdout);
        std::wstring line;
        if (!std::getline(std::wcin, line)) {
            return false;
        }
        if (!line.empty() && (line[0] == L'q' || line[0] == L'Q')) {
            return false;
        }
    }
    return true;
}

bool ReadRegistryString(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD flags, std::wstring& out) {
    DWORD bytes = 0;
    LSTATUS st = RegGetValueW(root, subKey, valueName, flags, nullptr, nullptr, &bytes);
    if (st != ERROR_SUCCESS || bytes < sizeof(wchar_t)) {
        return false;
    }

    std::vector<wchar_t> buf(bytes / sizeof(wchar_t) + 1, L'\0');
    st = RegGetValueW(root, subKey, valueName, flags, nullptr, buf.data(), &bytes);
    if (st != ERROR_SUCCESS) {
        return false;
    }

    out.assign(buf.data());
    while (!out.empty() && (out.back() == L'\\' || out.back() == L'/')) {
        out.pop_back();
    }
    return !out.empty();
}

fs::path DetectDreamSeekerPath() {
    std::wstring installPath;
    if (ReadRegistryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Dantom\\BYOND", L"installpath",
                           RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, installPath) ||
        ReadRegistryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Dantom\\BYOND", L"installpath",
                           RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_SUBKEY_WOW6432KEY, installPath)) {
        fs::path candidate = fs::path(installPath) / L"bin" / L"dreamseeker.exe";
        if (fs::exists(candidate)) {
            return candidate;
        }
    }

    const wchar_t* fallbacks[] = {
        L"C:\\Program Files (x86)\\BYOND\\bin\\dreamseeker.exe",
        L"C:\\Program Files\\BYOND\\bin\\dreamseeker.exe",
    };
    for (const wchar_t* p : fallbacks) {
        fs::path candidate(p);
        if (fs::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

bool ExtractEmbeddedDll(const fs::path& destPath) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_REDSPACE_DLL), RT_RCDATA);
    if (!res) {
        std::wprintf(L"Error: Embedded %ls resource not found (Win32 error %lu).\n", kDllNameW, GetLastError());
        return false;
    }

    const DWORD resSize = SizeofResource(nullptr, res);
    HGLOBAL resHandle = LoadResource(nullptr, res);
    if (!resHandle || resSize == 0) {
        std::wprintf(L"Error: Failed to load embedded %ls resource (Win32 error %lu).\n", kDllNameW, GetLastError());
        return false;
    }

    const void* resData = LockResource(resHandle);
    if (!resData) {
        std::wprintf(L"Error: Failed to lock embedded %ls resource.\n", kDllNameW);
        return false;
    }

    fs::path tmpPath = destPath;
    tmpPath += L".tmp";

    HANDLE hFile = CreateFileW(tmpPath.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        std::wprintf(L"Error: Could not write %ls (Win32 error %lu).\n", destPath.c_str(), GetLastError());
        return false;
    }

    const auto* ptr = static_cast<const BYTE*>(resData);
    DWORD remaining = resSize;
    bool writeOk = true;
    while (remaining > 0) {
        DWORD written = 0;
        if (!WriteFile(hFile, ptr, remaining, &written, nullptr) || written == 0) {
            writeOk = false;
            break;
        }
        ptr += written;
        remaining -= written;
    }
    const DWORD writeErr = writeOk ? 0 : GetLastError();
    CloseHandle(hFile);

    if (!writeOk) {
        DeleteFileW(tmpPath.c_str());
        std::wprintf(L"Error: Failed writing %ls (Win32 error %lu).\n", destPath.c_str(), writeErr);
        return false;
    }

    if (!MoveFileExW(tmpPath.c_str(), destPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD moveErr = GetLastError();
        DeleteFileW(tmpPath.c_str());
        std::wprintf(L"Error: Could not replace %ls (Win32 error %lu).\n", destPath.c_str(), moveErr);
        return false;
    }

    return true;
}

bool RemoveLegacyDlls(const fs::path& binDir) {
    bool removedAny = false;
    std::error_code ec;
    for (const wchar_t* name : kLegacyDllsW) {
        const fs::path p = binDir / name;
        if (fs::exists(p, ec)) {
            fs::remove(p, ec);
            if (!ec) {
                std::wprintf(L"Removed legacy %ls.\n", p.c_str());
                removedAny = true;
            }
        }
    }
    return removedAny;
}

bool UninstallRedspace(const fs::path& dsPath, const fs::path& bakPath, const fs::path& dllPath,
                       bool alreadyPatched, const wchar_t* legacyDllName, bool interactive) {
    if (!EnsureDreamSeekerClosed(interactive)) {
        std::wprintf(L"Uninstall cancelled.\n");
        return false;
    }

    const bool anyPatch = alreadyPatched || (legacyDllName != nullptr);
    std::error_code ec;
    if (anyPatch) {
        if (fs::exists(bakPath, ec)) {
            fs::copy_file(bakPath, dsPath, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                std::wprintf(L"Error: Could not restore backup %ls (%hs).\n",
                             bakPath.c_str(), ec.message().c_str());
                return false;
            }
            fs::remove(bakPath, ec);
            std::wprintf(L"Restored %ls from backup.\n", dsPath.c_str());
        } else {
            const wchar_t* activeDll = alreadyPatched ? kDllNameW : legacyDllName;
            std::wprintf(L"Warning: %ls is patched for %ls, but backup %ls was not found.\n",
                         dsPath.c_str(), activeDll, bakPath.c_str());
            std::wprintf(L"Removing %ls without restoring dreamseeker.exe would prevent DreamSeeker from starting.\n",
                         activeDll);
            std::wprintf(L"Please repair or reinstall BYOND to restore dreamseeker.exe, then remove %ls.\n",
                         activeDll);
            return false;
        }
    } else if (fs::exists(bakPath, ec)) {
        fs::remove(bakPath, ec);
        std::wprintf(L"Removed leftover backup %ls.\n", bakPath.c_str());
    }

    bool removedAnyDll = false;
    if (fs::exists(dllPath, ec)) {
        fs::remove(dllPath, ec);
        if (ec) {
            std::wprintf(L"Error: Could not remove %ls (%hs).\n", dllPath.c_str(), ec.message().c_str());
            return false;
        }
        std::wprintf(L"Removed %ls.\n", dllPath.c_str());
        removedAnyDll = true;
    }
    if (legacyDllName != nullptr) {
        removedAnyDll = RemoveLegacyDlls(dsPath.parent_path()) || removedAnyDll;
    }

    if (!anyPatch && !removedAnyDll) {
        std::wprintf(L"Redspace does not appear to be installed at %ls.\n", dsPath.parent_path().c_str());
        return true;
    }

    std::wprintf(L"Uninstall complete. (Your redspace.ini config, if present, was kept.)\n");
    return true;
}

bool InstallOrUpdateRedspace(const fs::path& dsPath, const fs::path& bakPath, const fs::path& dllPath,
                             PEFile& pe, bool alreadyPatched, const wchar_t* legacyDllName,
                             bool interactive, bool force) {
    if (!EnsureDreamSeekerClosed(interactive)) {
        std::wprintf(L"Installation cancelled.\n");
        return false;
    }

    const ByondVersion ver = ReadByondVersion(dsPath);
    if (ver.valid) {
        std::wprintf(L"Detected BYOND %u.%u.\n", static_cast<unsigned>(ver.major), static_cast<unsigned>(ver.build));
        if (!IsSupportedByondVersion(ver) && !force) {
            std::wprintf(L"Warning: BYOND %u.%u is older than the minimum supported build (%u.%u).\n",
                         static_cast<unsigned>(ver.major), static_cast<unsigned>(ver.build),
                         static_cast<unsigned>(kMinByondMajor), static_cast<unsigned>(kMinByondBuild));
            if (!interactive) {
                std::wprintf(L"Aborting (pass --force to patch anyway).\n");
                return false;
            }
            std::wprintf(L"Continue anyway? [y/N]: ");
            std::fflush(stdout);
            std::wstring line;
            std::getline(std::wcin, line);
            if (line.empty() || (line[0] != L'y' && line[0] != L'Y')) {
                std::wprintf(L"Installation cancelled.\n");
                return false;
            }
        }
    }

    if (alreadyPatched) {
        std::wprintf(L"Updating %ls...\n", dllPath.c_str());
        if (!ExtractEmbeddedDll(dllPath)) {
            return false;
        }
        std::wprintf(L"Updated %ls (dreamseeker.exe is already patched).\n", kDllNameW);
        return true;
    }

    std::error_code ec;
    if (legacyDllName != nullptr) {
        std::wprintf(L"Detected legacy %ls patch on dreamseeker.exe.\n", legacyDllName);
        if (!fs::exists(bakPath, ec)) {
            std::wprintf(L"Error: Cannot upgrade cleanly because backup %ls was not found.\n", bakPath.c_str());
            std::wprintf(L"Please repair or reinstall BYOND to restore an unpatched dreamseeker.exe, then re-run redspace.exe.\n");
            return false;
        }

        PEFile bakPe;
        if (!bakPe.loadFromFile(bakPath.c_str()) || bakPe.hasImport(kDllName) || FindLegacyImport(bakPe) != nullptr) {
            std::wprintf(L"Error: Backup %ls is not a clean unpatched dreamseeker.exe.\n", bakPath.c_str());
            std::wprintf(L"Please repair or reinstall BYOND, then re-run redspace.exe.\n");
            return false;
        }

        std::wprintf(L"Restoring unpatched dreamseeker.exe from %ls...\n", bakPath.c_str());
        fs::copy_file(bakPath, dsPath, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            std::wprintf(L"Error: Could not restore %ls (%hs).\n", dsPath.c_str(), ec.message().c_str());
            return false;
        }
        if (!pe.loadFromFile(dsPath.c_str())) {
            std::wprintf(L"Error: Could not reload restored %ls: %hs\n", dsPath.c_str(), pe.lastError().c_str());
            return false;
        }
        RemoveLegacyDlls(dsPath.parent_path());
    } else {
        const bool hadBak = fs::exists(bakPath, ec);
        if (hadBak) {
            std::wprintf(L"BYOND appears to have updated; refreshing backup %ls...\n", bakPath.c_str());
        } else {
            std::wprintf(L"Creating backup %ls...\n", bakPath.c_str());
        }

        fs::copy_file(dsPath, bakPath, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            std::wprintf(L"Error: Could not create backup %ls (%hs).\n", bakPath.c_str(), ec.message().c_str());
            return false;
        }
    }

    std::wprintf(L"Extracting %ls...\n", dllPath.c_str());
    if (!ExtractEmbeddedDll(dllPath)) {
        return false;
    }

    std::wprintf(L"Patching %ls...\n", dsPath.c_str());
    const char* functions[] = { kExportFunc };
    pe.addImport(kDllName, functions, 1);
    pe.addSection(kPatchSection, 0x1000, false);

    if (!pe.saveToFile(dsPath.c_str())) {
        std::wprintf(L"Error: Failed to save patched executable: %hs\n", pe.lastError().c_str());
        return false;
    }

    std::wprintf(L"\nDone! Installed %ls and patched dreamseeker.exe.\n", kDllNameW);
    std::wprintf(L"Backup saved at: %ls\n", bakPath.c_str());
    std::wprintf(L"Settings are saved automatically in Documents\\BYOND\\redspace.ini (editable in-game via Settings & Spoofer).\n");
    std::wprintf(L"Re-run redspace.exe anytime to update or uninstall.\n");
    return true;
}

void PrintUsage() {
    std::wprintf(
        L"Usage:\n"
        L"  redspace.exe [options] [path\\to\\dreamseeker.exe]\n\n"
        L"Options:\n"
        L"  --install,   /install,   -i   Install or update without prompting\n"
        L"  --uninstall, /uninstall, -u   Restore dreamseeker.exe.bak and remove redspace.dll\n"
        L"  --force,     /force,     -f   Bypass the minimum BYOND version check\n"
        L"  --no-pause                    Do not wait for Enter before exiting\n"
        L"  --help,      /help,      -h   Show this help message\n\n"
        L"Double-click redspace.exe (or drag dreamseeker.exe onto it) for interactive mode.\n");
}

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    SetConsoleTitleW(L"Redspace Installer");
    std::wprintf(L"Redspace Installer (DreamSeeker Patcher)\n");
    std::wprintf(L"========================================\n");

    enum class Mode { Auto, Install, Uninstall };
    Mode mode = Mode::Auto;
    bool noPause = false;
    bool force = false;
    fs::path targetPath;

    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (_wcsicmp(arg.c_str(), L"--uninstall") == 0 ||
            _wcsicmp(arg.c_str(), L"/uninstall") == 0 ||
            _wcsicmp(arg.c_str(), L"-u") == 0) {
            mode = Mode::Uninstall;
        } else if (_wcsicmp(arg.c_str(), L"--install") == 0 ||
                   _wcsicmp(arg.c_str(), L"/install") == 0 ||
                   _wcsicmp(arg.c_str(), L"-i") == 0) {
            mode = Mode::Install;
        } else if (_wcsicmp(arg.c_str(), L"--force") == 0 ||
                   _wcsicmp(arg.c_str(), L"/force") == 0 ||
                   _wcsicmp(arg.c_str(), L"-f") == 0) {
            force = true;
        } else if (_wcsicmp(arg.c_str(), L"--no-pause") == 0) {
            noPause = true;
        } else if (_wcsicmp(arg.c_str(), L"--help") == 0 ||
                   _wcsicmp(arg.c_str(), L"/help") == 0 ||
                   _wcsicmp(arg.c_str(), L"-h") == 0 ||
                   _wcsicmp(arg.c_str(), L"/?") == 0) {
            PrintUsage();
            WaitIfInteractive(noPause);
            return 0;
        } else if (targetPath.empty()) {
            targetPath = arg;
        } else {
            std::wprintf(L"Unknown argument: %ls\n\n", arg.c_str());
            PrintUsage();
            WaitIfInteractive(noPause);
            return 1;
        }
    }

    if (targetPath.empty()) {
        targetPath = DetectDreamSeekerPath();
        if (targetPath.empty()) {
            std::wprintf(L"Could not locate dreamseeker.exe automatically.\n"
                         L"Drag dreamseeker.exe onto redspace.exe or pass its path on the command line.\n");
            WaitIfInteractive(noPause);
            return 1;
        }
    }

    std::error_code ec;
    if (!fs::exists(targetPath, ec)) {
        std::wprintf(L"Error: Target file not found: %ls\n", targetPath.c_str());
        WaitIfInteractive(noPause);
        return 1;
    }

    std::wprintf(L"Target: %ls\n", targetPath.c_str());

    PEFile pe;
    if (!pe.loadFromFile(targetPath.c_str())) {
        std::wprintf(L"Error: Could not parse %ls: %hs\n", targetPath.c_str(), pe.lastError().c_str());
        WaitIfInteractive(noPause);
        return 1;
    }

    fs::path bakPath = targetPath;
    bakPath += L".bak";
    const fs::path dllPath       = targetPath.parent_path() / kDllNameW;
    const bool alreadyPatched    = pe.hasImport(kDllName);
    const wchar_t* legacyDllName = FindLegacyImport(pe);
    const bool interactive       = !noPause;

    bool ok = false;
    if (mode == Mode::Uninstall) {
        ok = UninstallRedspace(targetPath, bakPath, dllPath, alreadyPatched, legacyDllName, interactive);
    } else if (mode == Mode::Install || !alreadyPatched) {
        ok = InstallOrUpdateRedspace(targetPath, bakPath, dllPath, pe,
                                     alreadyPatched, legacyDllName, interactive, force);
    } else {
        std::wprintf(L"\ndreamseeker.exe is already patched for %ls.\n", kDllNameW);
        std::wprintf(L"  [U] Update %ls (default)\n", kDllNameW);
        std::wprintf(L"  [R] Uninstall (restore backup and remove %ls)\n", kDllNameW);
        std::wprintf(L"  [Q] Cancel\n");
        std::wprintf(L"Select action [U/R/Q]: ");
        std::fflush(stdout);

        std::wstring line;
        std::getline(std::wcin, line);
        const wchar_t ch = line.empty() ? L'u' : static_cast<wchar_t>(std::towlower(line[0]));
        if (ch == L'u') {
            ok = InstallOrUpdateRedspace(targetPath, bakPath, dllPath, pe, true, legacyDllName, interactive, force);
        } else if (ch == L'r') {
            ok = UninstallRedspace(targetPath, bakPath, dllPath, true, legacyDllName, interactive);
        } else {
            std::wprintf(L"Cancelled.\n");
            ok = true;
        }
    }

    WaitIfInteractive(noPause);
    return ok ? 0 : 1;
}
