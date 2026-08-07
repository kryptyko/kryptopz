#pragma once
#include "gui_includes.hpp"

inline static bool DebugWindow = false;

inline void RenderConfig() {
    auto draw = ImGui::GetWindowDrawList();
    auto pos = ImGui::GetWindowPos();

    draw->AddText(Fonts::medium, 15.0f, ImVec2(pos.x + 25, pos.y + 65), ImColor(1.0f, 1.0f, 1.0f, 0.8f), "Config");

    ImGui::SetCursorPos({ 25, 92 });
    ImGui::BeginGroup(); {
        //ImGui::Checkbox("Show Debug Window", &DebugWindow);
        ImGui::Checkbox("Scroll through Kryptopz", &GLOBAL_SCROLLING);
        ImGui::Checkbox("Click through Kryptopz", &GLOBAL_CLICKS);

        if (ImGui::Button("Reload Java Hook"))
            KryptopzJava::Reload();
    }
    ImGui::EndGroup();

#ifdef _DEBUG
    ImGui::SetCursorPos({ 285, 92 });
    ImGui::BeginGroup(); {
        ImGui::Checkbox("Background thread update", &BACKGROUND_THREAD_RUNNING);
    }
    ImGui::EndGroup();
#endif
}
