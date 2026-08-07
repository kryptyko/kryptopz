#pragma once
#include "../../dependencies/imgui/imgui.h"
#include "online/players.hpp"

enum Onlineheads {
    Players,
    Troll,
    OnlineMisc,
};

inline void RenderOnline() {
    auto draw = ImGui::GetWindowDrawList();
    auto pos = ImGui::GetWindowPos();
    auto size = ImGui::GetWindowSize();
    static Onlineheads OnlineHeadSelected = Players;

    draw->AddRectFilled(ImVec2(pos.x, pos.y + 50), ImVec2(pos.x + size.x, pos.y + 85), ImColor(24, 24, 24));

    ImGui::SetCursorPos({ 25, 58 });
    ImGui::BeginGroup(); {
        if (elements::tab("Players", OnlineHeadSelected == Players)) OnlineHeadSelected = Players;
        /*ImGui::SameLine();
        if (elements::tab("Troll", OnlineHeadSelected == Troll)) OnlineHeadSelected = Troll;
        ImGui::SameLine();
        if (elements::tab("Misc", OnlineHeadSelected == OnlineMisc)) OnlineHeadSelected = OnlineMisc;*/
    }
    ImGui::EndGroup();

    switch (OnlineHeadSelected) {
        case Onlineheads::Players:
            RenderOnlinePlayers();
            break;
        case Troll:
            break;
        case OnlineMisc:
            break;
    }
}
