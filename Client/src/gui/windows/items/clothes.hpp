#pragma once
#include "../../../includes.h"
#include "../../../jvm/game/item.h"
#include <iostream>
#include <vector>

using namespace Base;

inline std::vector<Item*> vClotheItems = {
    // Top
    new Item("", "Base.", "Top"),

    // Bottom
    new Item("", "Base.", "Bottom"),

    // Head
    new Item("", "Base.", "Head"),

    // Hands
    new Item("", "Base.", "Hands"),

    // Shoes
    new Item("", "Base.", "Shoes"),

    // Accessories
    new Item("", "Base.", "Accessories"),
};

inline const char* clothFilters[] = {
    "All Clothes",
    "Top",
    "Bottom",
    "Head",
    "Hands",
    "Shoes",
    "Accessories",
};

inline void RenderClothesItems() {
    static int filterIndex = 0;
    static int amountSpawn = 1;
    const char* selectedFilter = clothFilters[filterIndex];

    ImGui::SetCursorPos({ 25, 100 });
    ImGui::BeginChild("##ClothesChild", ImVec2(295, 225), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::BeginTable("##ItemsTable", 2, 0);
            ImGui::TableSetupColumn("SpawnButton", ImGuiTableColumnFlags_WidthFixed, 50.0f);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 200.0f);
    
            for (const Base::Item* pItem : vClotheItems)
            {
                if (strcmp(selectedFilter, "All Clothes") == 0 || strcmp(selectedFilter, pItem->Description) == 0)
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
        ImGui::BeginChild("##SelectClothFilter", ImVec2(180, 45), false, ImGuiWindowFlags_NoScrollbar);
            ImGui::SetNextItemWidth(60.0f);
            ImGui::Combo("Filters", &filterIndex, clothFilters, IM_ARRAYSIZE(clothFilters));
        ImGui::EndChild();
        // ImGui::Text("Selected Filter -> %s", selectedFilter);

        ImGui::SetNextItemWidth(160.0f);
        ImGui::InputInt("Amount", &amountSpawn);
        if (amountSpawn < 1)
            amountSpawn = 1; // MIN AMOUNT SPAWN 1
    }
    ImGui::EndGroup();
}