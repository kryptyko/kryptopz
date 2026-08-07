#pragma once
#include "gui_includes.hpp"

inline void RenderAbout() {
    auto pos = ImGui::GetWindowPos();
    auto size = ImGui::GetWindowSize();

    ImGui::SetCursorPos({ 155, 70 });
    ImGui::BeginChild("##credits", ImVec2(280, 150), false, ImGuiWindowFlags_NoScrollbar); {
        ImGui::SetCursorPos({ 0, 0 });
        ImGui::Text("Thanks to @redfane0212 for the JVM hook.");
        ImGui::SetCursorPos({ 2, 17 });
        ImGui::Text("Thanks to @phyllo for the PZ Megathread.");
    }
    ImGui::EndChild();
}
