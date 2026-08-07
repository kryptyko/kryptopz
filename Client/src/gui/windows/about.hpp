#pragma once
#include "gui_includes.hpp"

inline void RenderAbout() {
    auto pos = ImGui::GetWindowPos();
    auto size = ImGui::GetWindowSize();

    ImGui::SetCursorPos({ 155, 70 });
    ImGui::BeginChild("##credits", ImVec2(280, 150), false, ImGuiWindowFlags_NoScrollbar); {
        ImGui::SetCursorPos({ 0, 0 });
    }
    ImGui::EndChild();
}
