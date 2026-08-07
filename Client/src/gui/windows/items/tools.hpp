#pragma once
#include "../../../includes.h"
#include "../../../jvm/game/item.h"
#include <iostream>
#include <vector>

using namespace Base;

inline std::vector<Item*> vToolsItems = {
    // Top
    new Item("Splint", "Base.Splint", "Bandages"),
};

inline const char* toolsFilters[] = {
    "All Tools",
};

inline void RenderToolsItems() {
    static int filterIndex = 0;
    static int amountSpawn = 1;
    const char* selectedFilter = toolsFilters[filterIndex];

    ImGui::SetCursorPos({ 25, 100 });
    ImGui::BeginChild("##ToolsChild", ImVec2(295, 225), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::BeginTable("##ItemsTable", 2, 0);
            ImGui::TableSetupColumn("SpawnButton", ImGuiTableColumnFlags_WidthFixed, 50.0f);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 200.0f);
    
            for (const Base::Item* pItem : vToolsItems)
            {
                if (strcmp(selectedFilter, "All Misc") == 0 || strcmp(selectedFilter, pItem->Description) == 0)
                {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    if (ImGui::Button(("Spawn##" + std::string(pItem->Id)).c_str()))
                        Base::Item::Spawn(pItem->Id, amountSpawn);

                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%s", pItem->Name);
                }
            }
        ImGui::EndTable();
        ImGui::Spacing(); ImGui::Spacing();
    ImGui::EndChild();

    ImGui::SetCursorPos({ 330, 100 });
    ImGui::BeginGroup(); {
        ImGui::BeginChild("##SelectToolsFilter", ImVec2(180, 45), false, ImGuiWindowFlags_NoScrollbar);
            ImGui::SetNextItemWidth(60.0f);
            ImGui::Combo("Filters", &filterIndex, toolsFilters, IM_ARRAYSIZE(toolsFilters));
        ImGui::EndChild();

        ImGui::SetNextItemWidth(160.0f);
        ImGui::InputInt("Amount", &amountSpawn);
        if (amountSpawn < 1)
            amountSpawn = 1; // MIN AMOUNT SPAWN 1
    }
    ImGui::EndGroup();
}