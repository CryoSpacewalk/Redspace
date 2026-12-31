#include "ui/menu.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>

#include "byond/offsets.h"
#include "core/config.h"
#include "core/console.h"
#include "core/hotkeys.h"
#include "core/timers.h"
#include "features/aimbot.h"
#include "features/state.h"

namespace {

void DrawSettingsWindow(bool* open) {
    if (!open || !*open) return;

    static char hashInput[0x21]{};
    static bool hashInputInitialized = false;
    static std::string spooferStatus;
    if (!hashInputInitialized) {
        strncpy_s(hashInput, sizeof(hashInput), g_activeHashStr, _TRUNCATE);
        hashInputInitialized = true;
    }

    ImGui::Begin("Settings & Spoofer", open,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);

    ImGui::SeparatorText("Config File");
    ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 420.0f);
    if (g_config.path.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f),
                           "Running in-memory only (no writable config path found).");
    } else {
        ImGui::Text("Path: %s", g_config.path.c_str());
    }
    ImGui::PopTextWrapPos();

    if (!g_config.path.empty()) {
        if (ImGui::Button("Open byondred.ini")) OpenConfigFile();
        ImGui::SameLine();
        if (ImGui::Button("Open folder")) OpenConfigFolder();
        ImGui::SameLine();
    }
    if (ImGui::Button("Reset settings")) {
        ResetSettingsToDefaults();
        spooferStatus = "Settings reset to defaults.";
    }

    ImGui::Spacing();
    ImGui::SeparatorText("General");
    ImGui::SliderFloat("Font scale", &g_fontScale, 0.5f, 4.0f, "%.2f");
    if (ImGui::IsItemDeactivatedAfterEdit())
        g_config.SetFloat("font-size", g_fontScale);

    if (ImGui::Checkbox("Auto-inject UI on launch (next launch)", &g_uiAutoStart))
        g_config.SetBool("autoinject-ui", g_uiAutoStart);
    if (ImGui::Checkbox("Enable gameplay hooks (next launch)", &g_cheatEnabled))
        g_config.SetBool("cheat-enabled", g_cheatEnabled);

    ImGui::Spacing();
    ImGui::SeparatorText("CID Spoofer");
    if (ImGui::Checkbox("Enable CID spoofer", &g_enableSpoof))
        g_config.SetBool("spoofer-enabled", g_enableSpoof);
    if (ImGui::Checkbox("Randomize hash on every launch", &g_randomizeHashEachLaunch))
        g_config.SetBool("randomize-hash-each-launch", g_randomizeHashEachLaunch);

    ImGui::Text("Active hash: %s", g_activeHashStr[0] ? g_activeHashStr : "(none)");
    ImGui::Text("Active CID:  %u", ComputeCidFromHash(g_activeHashStr));

    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputText("MD5 hash", hashInput, sizeof(hashInput), ImGuiInputTextFlags_CharsHexadecimal);
    ImGui::SameLine();
    if (ImGui::Button("Apply")) {
        if (SetSpooferHash(hashInput, true)) {
            strncpy_s(hashInput, sizeof(hashInput), g_activeHashStr, _TRUNCATE);
            char msg[96]{};
            std::snprintf(msg, sizeof(msg), "Saved hash (CID %u).", ComputeCidFromHash(g_activeHashStr));
            spooferStatus = msg;
        } else {
            spooferStatus = "Hash must be exactly 32 hex characters.";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Randomize")) {
        const std::string fresh = GenerateRandomMd5Hash();
        SetSpooferHash(fresh.c_str(), true);
        strncpy_s(hashInput, sizeof(hashInput), g_activeHashStr, _TRUNCATE);
        char msg[96]{};
        std::snprintf(msg, sizeof(msg), "Generated new hash (CID %u).", ComputeCidFromHash(g_activeHashStr));
        spooferStatus = msg;
    }

    ImGui::TextDisabled("Spoofer changes apply on next server connect or launch.");
    if (!spooferStatus.empty())
        ImGui::TextWrapped("%s", spooferStatus.c_str());

    ImGui::End();
}

} // namespace

void DrawMainMenu() {
    static bool debug = false;
    static bool showConsole = false;

    FlushDirtyHotkeys(g_config.path.c_str());

    ImGui::Begin("ByondRedemption 1.0.1667", nullptr,
                 ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoResize);

    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const ImVec2 bgMin = ImGui::GetWindowPos();
    const ImVec2 bgMax{ bgMin.x + ImGui::GetWindowSize().x, bgMin.y + ImGui::GetWindowSize().y };
    bg->PushClipRect(bgMin, bgMax, true);
    bg->AddRectFilled(bgMin, bgMax, IM_COL32(33, 36, 43, 255), 0.0f, ImDrawFlags_None);
    bg->PopClipRect();

    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu("Options")) {
            ImGui::MenuItem("Settings & Spoofer", "", &g_showSettingsPanel);
            ImGui::MenuItem("Hotkeys", "", &g_hotkeyEditorUi);
            ImGui::Separator();
            if (ImGui::MenuItem("Non-Alive target restriction", "", &g_aliveOnly))
                g_config.SetBool("alive-only", g_aliveOnly);
            if (ImGui::MenuItem("Safeguard", "", &g_safeguard))
                g_config.SetBool("safeguard", g_safeguard);
            if (ImGui::MenuItem("Sort mobs", "", &g_sortMobsByIdFlag))
                g_config.SetBool("sort-mobs", g_sortMobsByIdFlag);
            ImGui::Separator();
            ImGui::MenuItem("Console", "", &showConsole);
            ImGui::MenuItem("Debug", "", &debug);
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }
    if (showConsole) DrawConsole(&showConsole);

    ImGui::Checkbox("Redirect click to nearest mob (aka aimbot)", &g_autoAim);
    ImGui::TextUnformatted("in 2N+1x2N+1 square around cursor (respects selected target)");
    ImGui::SliderInt("Aimbot radius", &g_redirectRadius, 0, 7);
    if (ImGui::IsItemDeactivatedAfterEdit())
        g_config.SetInt("aimbot-radius", g_redirectRadius);
    if (ImGui::Checkbox("Highlight aimbot", &g_hlAimbotEnabled))
        g_config.SetBool("highlight-aimbot", g_hlAimbotEnabled);

    ImGui::Checkbox("Autoclicker", &g_autoClickMode);
    ImGui::SliderInt("Autoclicker delay, ms:", &g_clickDelayMs, 50, 1500);
    if (ImGui::IsItemDeactivatedAfterEdit())
        g_config.SetInt("autoclicker-delay", g_clickDelayMs);
    if (ImGui::Checkbox("Hold-LMB autoclicker activation", &g_holdPrimaryEnabled))
        g_config.SetBool("hold-lmb-autoclick", g_holdPrimaryEnabled);
    if (ImGui::Checkbox("Require target for aimbot/clicker", &g_needTarget))
        g_config.SetBool("require-target", g_needTarget);
    if (ImGui::Checkbox("Hold Mouse4/5 for aimbot", &g_holdSideMouseReq))
        g_config.SetBool("hold-mouse45-aimbot", g_holdSideMouseReq);
    if (ImGui::Checkbox("Enable target select", &g_targetSelectEnabled))
        g_config.SetBool("target-select", g_targetSelectEnabled);
    if (ImGui::Checkbox("Alt+LMB target select", &g_altLmbSelectEnabled))
        g_config.SetBool("alt-lmb-select", g_altLmbSelectEnabled);

    if (ImGui::Button(g_fullBright ? "Disable fullbright" : "Enable fullbright"))
        ToggleFullbright();
    if (ImGui::Button("Toggle Vision"))
        SightToggle();
    if (ImGui::Checkbox("Uncloak mobs", &g_disableCloak))
        g_config.SetBool("uncloak-mobs", g_disableCloak);
    ImGui::Checkbox("Mobs/Friends list", &g_showMobListPanel);

    if (ImGui::Button("Settings & Spoofer")) g_showSettingsPanel = true;
    ImGui::SameLine();
    if (ImGui::Button("Edit hotkeys")) g_hotkeyEditorUi = true;
    ImGui::SameLine();
    if (ImGui::Button("Help/Controls")) g_showHelpOpen = true;

    if (g_showHelpOpen) {
        ImGui::Begin("Notice", &g_showHelpOpen,
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoResize);
        ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 420.0f);
        ImGui::TextUnformatted("Tested on local builds: Colonial Marines, Monkeystation, Aurora\n");
        ImGui::TextUnformatted("Please don't use this to compensate for lack of skill.\n");
        ImGui::TextUnformatted("\n");
        ImGui::TextUnformatted("Default Hotkeys (rebindable via Edit hotkeys):\n");
        ImGui::TextUnformatted("  Pause: Toggle NORMAL / THERMALS / XRAY / ESP\n");
        ImGui::TextUnformatted("  Scroll Lock: Toggle autoclicker\n");
        ImGui::TextUnformatted("  Insert: Toggle Fullbright\n");
        ImGui::TextUnformatted("  Home: Toggle click redirection\n");
        ImGui::TextUnformatted("  Shift + Home: Hide/Show GUI\n");
        ImGui::TextUnformatted("  MMB: Select target mob for autoclicker/redirect, or reset target\n");
        ImGui::TextUnformatted("\n");
        ImGui::TextUnformatted("Settings, hotkeys, and CID spoofer controls are saved automatically to byondred.ini "
                               "(typically in Documents\\BYOND\\byondred.ini). Use Settings & Spoofer to edit your "
                               "hash, toggle randomize-on-launch, adjust font scale, or open byondred.ini directly.\n");
        ImGui::TextUnformatted("\n");
        ImGui::TextUnformatted("Safeguard (in Options) restricts the aimbot from targeting unclickable or "
                               "completely invisible mobs.");
        ImGui::PopTextWrapPos();
        if (ImGui::Button("OK")) g_showHelpOpen = false;
        ImGui::End();
    }

    ImGui::TextUnformatted("Selected target:");
    ImGui::Text("%s", CidName(g_selected.kind, g_selected.id));
    {
        short ty = 0, tx = 0;
        if (g_playerTileY) std::memcpy(&ty, g_playerTileY, sizeof(ty));
        if (g_selfX)       std::memcpy(&tx, g_selfX, sizeof(tx));
        ImGui::Text("Player X:%i Y:%i", static_cast<int>(tx), static_cast<int>(ty));
    }

    if (debug) {
        const double perObj = g_trackedWrappersLive > 0
                                  ? g_buildTimer.Average() / static_cast<double>(g_trackedWrappersLive)
                                  : 0.0;
        ImGui::Text("avg mmi: %.1f \xc2\xb5s (st: %.1f) (%.3f/o)", g_tickTimerClock.Average(), g_buildTimer.Average(), perObj);
        ImGui::Text("btc:%lld fcc:%lld", g_trackedWrappersLive, g_effectsCreated);
    }
    ImGui::End();

    if (g_showMobListPanel) {
        long long playerId = 0;
        ReadPlayerCid(&playerId);
        playerId >>= 32;

        ImGui::Begin("Mobs List", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoResize);
        if (ImGui::Checkbox("Highlight friends", &g_hlFriends))
            g_config.SetBool("highlight-friends", g_hlFriends);
        ImGui::Checkbox("Aimbot", &g_autoAim);
        if (ImGui::Button("Clear friends list", ImVec2(0, 0))) g_friends.clear();

        std::unordered_set<unsigned long long> seen(g_friends.begin(), g_friends.end());

        if (ImGui::TreeNode("Friends")) {
            for (size_t i = 0; i < g_friends.size();) {
                ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(150, 25, 25, 255));
                const bool remove = ImGui::Button(("[-]##rem" + std::to_string(i)).c_str(), ImVec2(0, 0));
                ImGui::PopStyleColor();
                if (remove) {
                    const unsigned long long val = g_friends[i];
                    g_friends.erase(std::remove(g_friends.begin(), g_friends.end(), val), g_friends.end());
                    continue;
                }
                ImGui::SameLine();
                const auto* ref = reinterpret_cast<const ClickRef*>(&g_friends[i]);
                const ImU32 col = (ref->kind == g_selected.kind && ref->id == g_selected.id)
                                      ? IM_COL32(200, 50, 200, 255)
                                      : IM_COL32(50, 200, 50, 255);
                ImGui::PushStyleColor(ImGuiCol_Text, col);
                ImGui::Text("%s", CidName(ref->kind, ref->id));
                ImGui::PopStyleColor();
                ++i;
            }
            ImGui::TreePop();
        }

        for (size_t i = 0; i < g_curMobs.size(); ++i) {
            Wrapper* mob = g_curMobs[i];
            if ((mob->CidI64() >> 32) == playerId) continue;
            if (!seen.insert(mob->CidU64()).second) continue;

            ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(25, 150, 25, 255));
            const bool add = ImGui::Button(("[+]##add" + std::to_string(i)).c_str(), ImVec2(0, 0));
            ImGui::PopStyleColor();
            if (add) g_friends.push_back(mob->CidU64());
            ImGui::SameLine();

            const Cid r = mob->ref;
            const char* name = CidName(mob->kind, mob->id);
            if (mob->kind == g_selected.kind && r.id == g_selected.id) {
                ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(200, 50, 200, 255));
                ImGui::Text("%s", name);
                ImGui::PopStyleColor();
            } else {
                const SafeguardStatus st = CheckSafeguard(r);
                if (st == SafeguardStatus::Allowed) {
                    ImGui::Text("%s", name);
                } else {
                    ImU32 col = IM_COL32(100, 50, 100, 255);
                    if (st == SafeguardStatus::Flagged)        col = IM_COL32(60, 90, 160, 255);
                    else if (st == SafeguardStatus::LowHealth) col = IM_COL32(150, 180, 255, 255);
                    ImGui::PushStyleColor(ImGuiCol_Text, col);
                    ImGui::Text("%s", name);
                    ImGui::PopStyleColor();
                }
            }
        }
        ImGui::End();
    }

    DrawSettingsWindow(&g_showSettingsPanel);
    DrawHotkeysWindow(&g_hotkeyEditorUi, g_config.path.c_str());
}
