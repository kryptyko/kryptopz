#pragma once
#include "../../dependencies/imgui/imgui.h"
#include "../../sdk/esp_radar.hpp"

inline void RenderItems() {
    // Categorias canonicas: key (NormalizeCategory) + label de menu + toggle
    static const char* catKeys[] = { "Melee", "Firearm", "Ammo", "Food", "FirstAid", "Literature", "Clothing", "Other" };
    static const char* catLabels[] = { "Melee", "Firearms", "Ammo", "Food", "Medical", "Literature", "Clothing", "Other" };
    bool* catToggles[] = {
        &ESPRadar::bFilterMelee, &ESPRadar::bFilterFirearms, &ESPRadar::bFilterAmmo,
        &ESPRadar::bFilterFood, &ESPRadar::bFilterMedical, &ESPRadar::bFilterLiterature,
        &ESPRadar::bFilterClothing, &ESPRadar::bFilterOther
    };

    ImGui::SetCursorPos({ 25, 65 });
    ImGui::BeginChild("##ItemsChild", ImVec2(280, 250), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    {
        if (ImGui::CollapsingHeader("Item ESP Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Enable Item ESP", &ESPRadar::bEnableItems);
            ImGui::Checkbox("Nearby Items (Floating)", &ESPRadar::bShowItemsWindow);

            // Sin gate de bEnableItems: las categorias quedan siempre visibles (la
            // ventana "Nearby Items (Floating)" y el filtro whitelist tambien las usan).
            // Compacto: 2 checkboxes por fila (4 filas en vez de 8)
            for (int i = 0; i < 8; i++) {
                ImGui::Checkbox(catLabels[i], catToggles[i]);
                if (i % 2 == 0)
                    ImGui::SameLine();
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Checkbox("Unlimited Condition", &ESPRadar::bUnlimitedCondition);
        ImGui::Checkbox("AutoRepair Items", &ESPRadar::bAutoRepairItems);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Item Filter by Category");

        // Combo selector de categorias ACTIVAS (toggle ON). El indice es sobre la lista
        // dinamica de activas; se clampea si cambia la cantidad de activas.
        static int s_selIdx = 0;
        int activeCount = 0;
        for (int i = 0; i < 8; i++)
            if (*catToggles[i])
                activeCount++;
        if (activeCount == 0) {
            s_selIdx = -1;
            ImGui::TextDisabled("Enable at least one category");
        } else {
            if (s_selIdx < 0 || s_selIdx >= activeCount)
                s_selIdx = 0;

            int activeId = -1;
            int seen = 0;
            for (int i = 0; i < 8; i++) {
                if (*catToggles[i]) {
                    if (seen == s_selIdx) {
                        activeId = i;
                        break;
                    }
                    seen++;
                }
            }

            // Combo dinamico con BeginCombo
            const char* preview = (activeId >= 0) ? catLabels[activeId] : "?";
            if (ImGui::BeginCombo("Category", preview)) {
                int seen2 = 0;
                for (int i = 0; i < 8; i++) {
                    if (*catToggles[i]) {
                        bool isSel = (seen2 == s_selIdx);
                        if (ImGui::Selectable(catLabels[i], isSel))
                            s_selIdx = seen2;
                        if (isSel)
                            ImGui::SetItemDefaultFocus();
                        seen2++;
                    }
                }
                ImGui::EndCombo();
            }

            // Editor de patrones de la categoria seleccionada
            if (activeId >= 0) {
                const char* key = catKeys[activeId];
                auto& patterns = ESPRadar::g_CategoryWhitelist[key];

                static char filterBuf[128] = {0};
                ImGui::SetNextItemWidth(150.0f);
                ImGui::InputText("##whitelistInput", filterBuf, sizeof(filterBuf));
                ImGui::SameLine();
                if (ImGui::Button("Add") && filterBuf[0] != '\0') {
                    std::string pat(filterBuf);
                    bool dup = false;
                    for (const auto& p : patterns)
                        if (p == pat) { dup = true; break; }
                    if (!dup)
                        patterns.push_back(pat);
                    filterBuf[0] = '\0';
                }
                ImGui::SameLine();
                if (ImGui::Button("Clear"))
                    patterns.clear();

                if (patterns.empty()) {
                    ImGui::TextDisabled("No filter = show all");
                } else {
                    for (size_t i = 0; i < patterns.size(); i++) {
                        ImGui::Text("- %s", patterns[i].c_str());
                        ImGui::SameLine();
                        char rmId[32];
                        snprintf(rmId, sizeof(rmId), "x##w%d", (int)i);
                        if (ImGui::Button(rmId)) {
                            patterns.erase(patterns.begin() + i);
                            i--;
                        }
                    }
                }
            }
        }
    }
    ImGui::EndChild();
}
