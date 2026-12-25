#include "core/hotkeys.h"

#include <imgui.h>

#include <cstdio>
#include <cstring>
#include <filesystem>

#include "core/console.h"
#include "features/state.h"
#include "ui/overlay.h"

std::mutex                               g_hotkeyMutex;
bool                                     g_recordingKey = false;
std::string                              g_captureKeyName;
std::unordered_map<std::string, Hotkey*> g_hotkeyLookup;
std::vector<std::unique_ptr<Hotkey>>     g_allHotkeys;

namespace {

std::string MakeKeyString(int vk, bool shift, bool ctrl, bool alt) {
    return std::to_string(vk) + std::to_string(shift) + std::to_string(ctrl) + std::to_string(alt);
}

int ParseIntOrDefault(const char* s, int dflt) {
    try {
        return std::stoi(s);
    } catch (...) {
        return dflt;
    }
}

} // namespace

void Hotkey::Save(const char* iniPath) const {
    if (!iniPath || !iniPath[0]) return;
    WritePrivateProfileStringA(section.c_str(), "vk_code", std::to_string(vk_code).c_str(), iniPath);
    WritePrivateProfileStringA(section.c_str(), "block_input", std::to_string(block_input).c_str(), iniPath);
    WritePrivateProfileStringA(section.c_str(), "shift", std::to_string(shift).c_str(), iniPath);
    WritePrivateProfileStringA(section.c_str(), "ctrl", std::to_string(ctrl).c_str(), iniPath);
    WritePrivateProfileStringA(section.c_str(), "alt", std::to_string(alt).c_str(), iniPath);
}

void Hotkey::Load(const char* ini) {
    if (ini && ini[0]) {
        std::error_code ec;
        if (!std::filesystem::exists(ini, ec))
            Save(ini);

        char buf[16]{};
        GetPrivateProfileStringA(section.c_str(), "vk_code", "-1", buf, sizeof(buf), ini);
        if (std::strcmp(buf, "-1") == 0) Save(ini);

        const std::string defVk    = std::to_string(vk_code);
        const std::string defBlock = std::to_string(block_input ? 1 : 0);
        const std::string defShift = std::to_string(shift ? 1 : 0);
        const std::string defCtrl  = std::to_string(ctrl ? 1 : 0);
        const std::string defAlt   = std::to_string(alt ? 1 : 0);

        GetPrivateProfileStringA(section.c_str(), "vk_code", defVk.c_str(), buf, sizeof(buf), ini);
        vk_code = ParseIntOrDefault(buf, vk_code);
        GetPrivateProfileStringA(section.c_str(), "block_input", defBlock.c_str(), buf, sizeof(buf), ini);
        block_input = ParseIntOrDefault(buf, block_input ? 1 : 0) != 0;
        GetPrivateProfileStringA(section.c_str(), "shift", defShift.c_str(), buf, sizeof(buf), ini);
        shift = ParseIntOrDefault(buf, shift ? 1 : 0) != 0;
        GetPrivateProfileStringA(section.c_str(), "ctrl", defCtrl.c_str(), buf, sizeof(buf), ini);
        ctrl = ParseIntOrDefault(buf, ctrl ? 1 : 0) != 0;
        GetPrivateProfileStringA(section.c_str(), "alt", defAlt.c_str(), buf, sizeof(buf), ini);
        alt = ParseIntOrDefault(buf, alt ? 1 : 0) != 0;
    }

    std::lock_guard<std::mutex> lock(g_hotkeyMutex);
    key = MakeKeyString(vk_code, shift, ctrl, alt);
    g_hotkeyLookup[key] = this;
}

const char* KeyName(UINT vk) {
    switch (vk) {
    case VK_LBUTTON:          return "Mouse 1";
    case VK_RBUTTON:          return "Mouse 2";
    case VK_MBUTTON:          return "Mouse 3";
    case VK_XBUTTON1:         return "Mouse 4";
    case VK_XBUTTON2:         return "Mouse 5";
    case VK_BACK:             return "Backspace";
    case VK_TAB:              return "Tab";
    case VK_RETURN:           return "Enter";
    case VK_PAUSE:            return "Pause";
    case VK_CAPITAL:          return "Caps Lock";
    case VK_ESCAPE:           return "Escape";
    case VK_SPACE:            return "Space";
    case VK_PRIOR:            return "Page Up";
    case VK_NEXT:             return "Page Down";
    case VK_END:              return "End";
    case VK_HOME:             return "Home";
    case VK_LEFT:             return "Left";
    case VK_UP:               return "Up";
    case VK_RIGHT:            return "Right";
    case VK_DOWN:             return "Down";
    case VK_SNAPSHOT:         return "Print Screen";
    case VK_INSERT:           return "Insert";
    case VK_DELETE:           return "Delete";
    case VK_LWIN:             return "Left Win";
    case VK_RWIN:             return "Right Win";
    case VK_APPS:             return "Menu";
    case VK_NUMPAD0:          return "Num 0";
    case VK_NUMPAD1:          return "Num 1";
    case VK_NUMPAD2:          return "Num 2";
    case VK_NUMPAD3:          return "Num 3";
    case VK_NUMPAD4:          return "Num 4";
    case VK_NUMPAD5:          return "Num 5";
    case VK_NUMPAD6:          return "Num 6";
    case VK_NUMPAD7:          return "Num 7";
    case VK_NUMPAD8:          return "Num 8";
    case VK_NUMPAD9:          return "Num 9";
    case VK_MULTIPLY:         return "Num *";
    case VK_ADD:              return "Num +";
    case VK_SEPARATOR:        return "Separator";
    case VK_SUBTRACT:         return "Num -";
    case VK_DECIMAL:          return "Num .";
    case VK_DIVIDE:           return "Num /";
    case VK_NUMLOCK:          return "Num Lock";
    case VK_F1:               return "F1";
    case VK_F2:               return "F2";
    case VK_F3:               return "F3";
    case VK_F4:               return "F4";
    case VK_F5:               return "F5";
    case VK_F6:               return "F6";
    case VK_F7:               return "F7";
    case VK_F8:               return "F8";
    case VK_F9:               return "F9";
    case VK_F10:              return "F10";
    case VK_F11:              return "F11";
    case VK_F12:              return "F12";
    case VK_LSHIFT:           return "Left Shift";
    case VK_RSHIFT:           return "Right Shift";
    case VK_LCONTROL:         return "Left Ctrl";
    case VK_RCONTROL:         return "Right Ctrl";
    case VK_LMENU:            return "Left Alt";
    case VK_RMENU:            return "Right Alt";
    case VK_VOLUME_MUTE:      return "Vol Mute";
    case VK_VOLUME_DOWN:      return "Vol Down";
    case VK_VOLUME_UP:        return "Vol Up";
    case VK_MEDIA_NEXT_TRACK: return "Next Track";
    case VK_MEDIA_PREV_TRACK: return "Prev Track";
    case VK_MEDIA_STOP:       return "Media Stop";
    case VK_MEDIA_PLAY_PAUSE: return "Play/Pause";
    default:                  break;
    }

    thread_local char buf[256];
    const UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    if (!GetKeyNameTextA(static_cast<LONG>(sc << 16), buf, sizeof(buf)))
        std::snprintf(buf, sizeof(buf), "Key 0x%X", vk);
    return buf;
}

void Hotkey::DrawEditor(const char* ini) {
    int curVk = 0;
    bool curShift = false;
    bool curCtrl = false;
    bool curAlt = false;
    std::string curKey;
    bool recordingThis = false;
    {
        std::lock_guard<std::mutex> lock(g_hotkeyMutex);
        curVk = vk_code;
        curShift = shift;
        curCtrl = ctrl;
        curAlt = alt;
        curKey = key;
        recordingThis = g_recordingKey && (g_captureKeyName == key);
    }

    bool startRecording = false;
    if (ImGui::TreeNode(section.c_str())) {
        const std::string label =
            recordingThis
                ? "Press a key..."
                : (std::string(KeyName(static_cast<UINT>(curVk))) + "##" + curKey);
        if (ImGui::Button(label.c_str()))
            startRecording = true;
        ImGui::SameLine();
        ImGui::Checkbox((std::string("Shift##") + curKey).c_str(), &curShift);
        ImGui::SameLine();
        ImGui::Checkbox((std::string("Ctrl##") + curKey).c_str(), &curCtrl);
        ImGui::SameLine();
        ImGui::Checkbox((std::string("Alt##") + curKey).c_str(), &curAlt);
        ImGui::TreePop();
    }

    bool shouldSave = false;
    Hotkey snapshot;
    {
        std::lock_guard<std::mutex> lock(g_hotkeyMutex);
        if (startRecording) {
            g_recordingKey = true;
            g_captureKeyName = key;
        }
        shift = curShift;
        ctrl = curCtrl;
        alt = curAlt;
        const std::string nk = MakeKeyString(vk_code, shift, ctrl, alt);
        if (!g_recordingKey && nk != key) {
            if (const auto it = g_hotkeyLookup.find(key); it != g_hotkeyLookup.end() && it->second == this)
                g_hotkeyLookup.erase(it);
            g_hotkeyLookup[nk] = this;
            key = nk;
            snapshot = *this;
            shouldSave = true;
        }
    }
    if (shouldSave)
        snapshot.Save(ini);
}

void CreateDefaultHotkeys(const char* iniPath) {
    const Hotkey defaults[] = {
        Hotkey("fullbright",  VK_INSERT, true, false),
        Hotkey("sight",       VK_PAUSE,  true, false),
        Hotkey("autoclicker", VK_SCROLL, true, false),
        Hotkey("showui",      VK_HOME,   true, true),
        Hotkey("aimbot",      VK_HOME,   true, false),
    };
    for (const Hotkey& h : defaults) {
        auto ptr = std::make_unique<Hotkey>(h);
        ptr->Load(iniPath);
        g_allHotkeys.push_back(std::move(ptr));
    }
}

bool RunHotkey(const Hotkey& h) {
    Log("%s [info] Parsing key %s, hotkey: %s", KeyName(static_cast<UINT>(h.vk_code)), h.section.c_str());
    if (h.section == "fullbright") {
        ToggleFullbright();
        Log("%s [info] HK Fullbright toggled");
        return h.block_input;
    }
    if (h.section == "aimbot") {
        g_autoAim = !g_autoAim;
        Log("%s [info] HK Aimbot toggled");
        return h.block_input;
    }
    if (h.section == "autoclicker") {
        g_autoClickMode = !g_autoClickMode;
        Log("%s [info] HK Autoclicker toggled");
        return h.block_input;
    }
    if (h.section == "showui") {
        g_uiVisible.store(!g_uiVisible.load(std::memory_order_relaxed), std::memory_order_relaxed);
        Log("%s [info] HK UI toggled");
        return h.block_input;
    }
    if (h.section == "sight") {
        SightToggle();
        Log("%s [info] HK sight toggled");
        return h.block_input;
    }
    return false;
}

bool TryCaptureHotkey(DWORD vk) {
    std::lock_guard<std::mutex> lock(g_hotkeyMutex);
    if (!g_recordingKey) return false;
    if (vk) {
        const auto it = g_hotkeyLookup.find(g_captureKeyName);
        if (it != g_hotkeyLookup.end())
            it->second->vk_code = static_cast<int>(vk);
        g_recordingKey = false;
        g_captureKeyName.clear();
        return true;
    }
    return false;
}

bool DispatchHotkey(DWORD vk, bool shift, bool ctrl, bool alt) {
    if (!vk) return false;
    Hotkey matched;
    bool found = false;
    {
        std::lock_guard<std::mutex> lock(g_hotkeyMutex);
        const auto it = g_hotkeyLookup.find(MakeKeyString(static_cast<int>(vk), shift, ctrl, alt));
        if (it != g_hotkeyLookup.end()) {
            matched = *it->second;
            found = true;
        }
    }
    return found && RunHotkey(matched);
}
