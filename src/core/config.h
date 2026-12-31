// INI configuration stored in a user-writable location (no registry writes).
#pragma once

#include <string>
#include <unordered_map>

struct Config {
    std::string                                  path;
    char                                         hashBuf[0x21] = "00000000000000000000000000000001";
    std::string                                  section = "settings";
    std::string                                  fileName = "redspace.ini";
    std::unordered_map<std::string, std::string> vals;
    std::unordered_map<std::string, std::string> defs;

    void          InitDefaults();
    void          Set(const std::string& k, const std::string& v);
    void          SetBool(const std::string& k, bool v);
    void          SetInt(const std::string& k, int v);
    void          SetFloat(const std::string& k, float v);
    void          Load();
    void          WriteDefaults() const;
    void          FillMissing();
    void          MigrateOldSpoofSection();
    std::string   Get(const std::string& k, const std::string& dflt);
    bool          GetBool(const std::string& k, bool dflt = false);
    int           GetInt(const std::string& k, int dflt = 0);
    unsigned long GetULong(const std::string& k, unsigned long dflt = 0);
    float         GetFloat(const std::string& k, float dflt = 0.0f);
};

extern Config g_config;

std::string GenerateRandomMd5Hash();
bool        IsValidMd5Hash(const char* s);
unsigned    ComputeCidFromHash(const char* hash32);
bool        SetSpooferHash(const char* hash32, bool persist = true);
void        ResetSettingsToDefaults();
void        OpenConfigFile();
void        OpenConfigFolder();
void        LoadConfig();
