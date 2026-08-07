#pragma once
#include "gui_includes.hpp"

enum debug_heads {
    GameLogs,
    Terminal,
    Testing,
};
inline debug_heads debug_head_selected = GameLogs;

inline void RenderDebugWindow() {
    ImGui::SetNextWindowSize({ 570, 340 });
    ImGui::SetNextWindowBgAlpha(0.95f);
    ImGui::Begin("Debug", nullptr, ImGuiWindowFlags_NoDecoration);
    {
        auto draw = ImGui::GetWindowDrawList();
        auto pos = ImGui::GetWindowPos();
        auto size = ImGui::GetWindowSize();

        draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + 51), ImColor(24, 24, 24), 9.0f, ImDrawFlags_RoundCornersTop);
        draw->AddRectFilledMultiColorRounded(pos, ImVec2(pos.x + 55, pos.y + 51), ImColor(1.0f, 1.0f, 1.0f, 0.00f), ImColor(1.0f, 1.0f, 1.0f, 0.05f), ImColor(1.0f, 1.0f, 1.0f, 0.00f), ImColor(1.0f, 1.0f, 1.0f, 0.00f), ImColor(1.0f, 1.0f, 1.0f, 0.05f), 9.0f, ImDrawFlags_RoundCornersTopLeft);

        draw->AddText(Fonts::semibold, 18.0f, ImVec2(pos.x + 25, pos.y + 13), ImColor(209, 41, 36), "Debug");
        draw->AddText(Fonts::semibold, 13.0f, ImVec2(pos.x + 25, pos.y + 28), ImColor(161, 40, 40), "kryptopz");

        ImGui::SetCursorPos({ 125, 19 });
        ImGui::BeginGroup(); {
            
            if (elements::tab("Logs", debug_head_selected == debug_heads::GameLogs)) debug_head_selected = debug_heads::GameLogs;
            ImGui::SameLine();
            if (elements::tab("Terminal", debug_head_selected == debug_heads::Terminal)) debug_head_selected = debug_heads::Terminal;
            ImGui::SameLine();
            if (elements::tab("Testing", debug_head_selected == debug_heads::Testing)) debug_head_selected = debug_heads::Testing;
            ImGui::SameLine();
            //ImGui::SetCursorPos({ size.x - 68, ImGui::GetCursorPosY() - 5 });
            //ImGui::Text("FPS %.1f", ImGui::GetIO().Framerate);
        }
        ImGui::EndGroup();

        //if (GetAsyncKeyState(VK_F9) & 1)
            //KryptopzSDK::Bindings::Player::GetInventoryItems();
            //KryptopzSDK::Bindings::Player::GetCoords(KryptopzSDK::JavaGlobals::instances.g_playerInstance);
            //KryptopzSDK::Bindings::Server::GetPlayers();
            //KryptopzSDK::logs.addLog("Gamemode %s\n", KryptopzSDK::Bindings::Game::GetGameMode());
        
        //if (GetAsyncKeyState(VK_F10) & 1)
            //KryptopzSDK::Bindings::Player::GetInventoryItems();
            //KryptopzSDK::logs.addLog("Gamemode %s\n", KryptopzSDK::Bindings::Game::GetGameMode());

        /*if (GetAsyncKeyState(VK_F9) & 1)
            KryptopzSDK::Bindings::Game::SetDebug(true);*/
    }
    ImGui::End();
}
