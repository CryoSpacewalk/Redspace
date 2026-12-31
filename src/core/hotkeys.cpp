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

bool IsModifierVk(DWORD vk) {
    switch (vk) {
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
        return true;
    default:
        return false;
    }
}

void ReindexHotkeyLocked(Hotkey* h) {
    if (const auto it = g_hotkeyLookup.find(h->key); it != g_hotkeyLookup.end() && it->second == h)
        g_hotkeyLookup.erase(it);
    h->key = MakeKeyString(h->vk_code, h->shift, h->ctrl, h->alt);
    g_hotkeyLookup[h->key] = h;
}

} // namespace

void Hotkey::Save(const char* iniPath) const {
    if (!iniPath || !iniPath[0]) return;
    WritePrivateProfileStringA(section.c_str(), "vk_code", std::to_string(vk_code).c_str(), iniPath);
    WritePrivateProfileStringA(section.c_str(), "block_input", std::to_string(block_input ? 1 : 0).c_str(), iniPath);
    WritePrivateProfileStringA(section.c_str(), "shift", std::to_string(shift ? 1 : 0).c_str(), iniPath);
    WritePrivateProfileStringA(section.c_str(), "ctrl", std::to_string(ctrl ? 1 : 0).c_str(), iniPath);
    WritePrivateProfileStringA(section.c_str(), "alt", std::to_string(alt ? 1 : 0).c_str(), iniPath);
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
    dirty = false;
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

void CreateDefaultHotkeys(const char* iniPath) {
    const Hotkey defaults[] = {
        Hotkey("fullbright",  "Fullbright",    VK_INSERT, true, false),
        Hotkey("sight",       "Toggle Vision", VK_PAUSE,  true, false),
        Hotkey("autoclicker", "Autoclicker",   VK_SCROLL, true, false),
        Hotkey("showui",      "Show/Hide UI",  VK_HOME,   true, true),
        Hotkey("aimbot",      "Aimbot",        VK_HOME,   true, false),
    };
    for (const Hotkey& h : defaults) {
        auto ptr = std::make_unique<Hotkey>(h);
        ptr->Load(iniPath);
        g_allHotkeys.push_back(std::move(ptr));
    }
}

void ResetDefaultHotkeys(const char* iniPath) {
    std::vector<Hotkey> snapshots;
    {
        std::lock_guard<std::mutex> lock(g_hotkeyMutex);
        g_recordingKey = false;
        g_captureKeyName.clear();
        g_hotkeyLookup.clear();
        for (const auto& h : g_allHotkeys) {
            h->vk_code     = h->default_vk;
            h->block_input = h->default_block;
            h->shift       = h->default_shift;
            h->ctrl        = h->default_ctrl;
            h->alt         = h->default_alt;
            h->key         = MakeKeyString(h->vk_code, h->shift, h->ctrl, h->alt);
            h->dirty       = false;
            g_hotkeyLookup[h->key] = h.get();
            snapshots.push_back(*h);
        }
    }
    for (const Hotkey& h : snapshots)
        h.Save(iniPath);
}

void FlushDirtyHotkeys(const char* iniPath) {
    std::vector<Hotkey> toSave;
    {
        std::lock_guard<std::mutex> lock(g_hotkeyMutex);
        for (const auto& h : g_allHotkeys) {
            if (h->dirty) {
                h->dirty = false;
                toSave.push_back(*h);
            }
        }
    }
    for (const Hotkey& h : toSave)
        h.Save(iniPath);
}

void DrawHotkeysWindow(bool* open, const char* iniPath) {
    if (!open || !*open) return;

    ImGui::Begin("Hotkeys", open,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);

    ImGui::TextDisabled("Click a key to rebind (press Esc to cancel).");

    if (ImGui::BeginTable("HotkeysTable", 4,
                          ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn("Action");
        ImGui::TableSetupColumn("Key");
        ImGui::TableSetupColumn("Modifiers");
        ImGui::TableSetupColumn("Block");
        ImGui::TableHeadersRow();

        for (const auto& ptr : g_allHotkeys) {
            Hotkey* h = ptr.get();
            int curVk = 0;
            bool curShift = false;
            bool curCtrl = false;
            bool curAlt = false;
            bool curBlock = false;
            bool recordingThis = false;
            {
                std::lock_guard<std::mutex> lock(g_hotkeyMutex);
                curVk         = h->vk_code;
                curShift      = h->shift;
                curCtrl       = h->ctrl;
                curAlt        = h->alt;
                curBlock      = h->block_input;
                recordingThis = g_recordingKey && (g_captureKeyName == h->section);
            }

            ImGui::TableNextRow();
            ImGui::PushID(h->section.c_str());

            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(h->label.c_str());

            ImGui::TableSetColumnIndex(1);
            const char* btnLabel = recordingThis ? "Press a key..." : KeyName(static_cast<UINT>(curVk));
            const bool startRecording = ImGui::Button(btnLabel, ImVec2(100.0f, 0.0f));

            ImGui::TableSetColumnIndex(2);
            bool modChanged = false;
            modChanged |= ImGui::Checkbox("Shift", &curShift);
            ImGui::SameLine();
            modChanged |= ImGui::Checkbox("Ctrl", &curCtrl);
            ImGui::SameLine();
            modChanged |= ImGui::Checkbox("Alt", &curAlt);

            ImGui::TableSetColumnIndex(3);
            const bool blockChanged = ImGui::Checkbox("##block", &curBlock);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Prevent BYOND from also receiving this key");

            ImGui::PopID();

            bool shouldSave = false;
            Hotkey snapshot;
            if (startRecording || modChanged || blockChanged) {
                std::lock_guard<std::mutex> lock(g_hotkeyMutex);
                if (startRecording) {
                    g_recordingKey   = true;
                    g_captureKeyName = h->section;
                }
                if (modChanged || blockChanged) {
                    h->shift       = curShift;
                    h->ctrl        = curCtrl;
                    h->alt         = curAlt;
                    h->block_input = curBlock;
                    ReindexHotkeyLocked(h);
                    h->dirty   = false;
                    snapshot   = *h;
                    shouldSave = true;
                }
            }
            if (shouldSave)
                snapshot.Save(iniPath);
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();
    if (ImGui::Button("Reset hotkeys to defaults"))
        ResetDefaultHotkeys(iniPath);

    ImGui::End();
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
    if (!vk || IsModifierVk(vk)) return true;

    if (vk == VK_ESCAPE) {
        g_recordingKey = false;
        g_captureKeyName.clear();
        return true;
    }

    for (const auto& h : g_allHotkeys) {
        if (h->section == g_captureKeyName) {
            h->vk_code = static_cast<int>(vk);
            ReindexHotkeyLocked(h.get());
            h->dirty = true;
            break;
        }
    }
    g_recordingKey = false;
    g_captureKeyName.clear();
    return true;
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
