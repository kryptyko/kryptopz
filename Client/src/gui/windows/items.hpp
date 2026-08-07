#pragma once
#include "../../dependencies/imgui/imgui.h"
#include "../../sdk/esp_radar.hpp"

inline void RenderItems() {
    auto draw = ImGui::GetWindowDrawList();
    auto pos = ImGui::GetWindowPos();
    auto size = ImGui::GetWindowSize();

    // Draw Item ESP Settings in the Items tab
    ImGui::SetCursorPos({ 25, 65 });
    ImGui::BeginGroup();
    ImGui::Text("Item ESP Settings");
    ImGui::Checkbox("Enable Item ESP", &ESPRadar::bEnableItems);
    if (ESPRadar::bEnableItems) {
        ImGui::Indent();
        ImGui::Checkbox("Melee Weapons", &ESPRadar::bFilterMelee);
        ImGui::Checkbox("Firearms", &ESPRadar::bFilterFirearms);
        ImGui::Checkbox("Ammo", &ESPRadar::bFilterAmmo);
        ImGui::Checkbox("Food", &ESPRadar::bFilterFood);
        ImGui::Checkbox("Medical", &ESPRadar::bFilterMedical);
        
        ImGui::Checkbox("Literature", &ESPRadar::bFilterLiterature);
        ImGui::Checkbox("Clothing", &ESPRadar::bFilterClothing);
        ImGui::Checkbox("Other", &ESPRadar::bFilterOther);
        ImGui::Unindent();
    }
    ImGui::EndGroup();
}
