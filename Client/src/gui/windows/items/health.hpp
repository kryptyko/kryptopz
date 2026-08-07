#pragma once
#include "../../../includes.h"
#include "../../../jvm/game/item.h"
#include <iostream>
#include <vector>

using namespace Base;

inline std::vector<Item*> vItems = {
    // Bandages
    new Item("Bandaids", "Base.Bandaid", "Bandages"),
    new Item("Bandage", "Base.AlcoholBandage", "Bandages"),
    new Item("Denim Strips", "Base.DenimStrips", "Bandages"),
    new Item("Leather Strips", "Base.LeatherStrips", "Bandages"),
    new Item("Ripped Sheets", "Base.AlcoholRippedSheets", "Bandages"),
    new Item("Splint", "Base.Splint", "Bandages"),

    // Disinfectants
    new Item("Alcohol Wipes", "Base.AlcoholWipes", "Disinfectants"),
    new Item("Disinfectant", "Base.Disinfectant", "Disinfectants"),
    new Item("Alcohol Cotton", "Base.AlcoholedCottonBalls", "Disinfectants"),
    new Item("Bourbon", "Base.WhiskeyFull", "Disinfectants"),

    // Herbs
    new Item("Black Sage", "Base.BlackSage", "Herbs"),
    new Item("Comfrey", "Base.Comfrey", "Herbs"),
    new Item("Common Mallow", "Base.CommonMallow", "Herbs"),
    new Item("Ginseng", "Base.Ginseng", "Herbs"),
    new Item("Lemongrass", "Base.LemonGrass", "Herbs"),
    new Item("Plantain", "Base.Plantain", "Herbs"),
    new Item("Garlic", "Base.WildGarlic", "Herbs"),
    
    // Equipment
    new Item("Cold Pack", "Base.Coldpack", "Equipment"),
    new Item("Cotton Balls", "Base.CottonBalls", "Equipment"),
    new Item("Mortar", "Base.MortarPestle", "Equipment"),
    new Item("Suture Needle", "Base.Sutureneedle", "Equipment"),
    new Item("Suture Holder", "Base.SutureNeedleHolder", "Equipment"),
    new Item("Tissue", "Base.Tissue", "Equipment"),
    new Item("Tweezers", "Base.Tweezers", "Equipment"),
    
    // Pharmaceuticals
    new Item("Antibiotics", "Base.Antibiotics", "Pharmaceuticals"),
    new Item("Antidepressants", "Base.PillsAntiDep", "Pharmaceuticals"),
    new Item("Beta Blockers", "Base.PillsBeta", "Pharmaceuticals"),
    new Item("Cigarettes", "Base.Cigarettes", "Pharmaceuticals"),
    new Item("Painkillers", "Base.Pills", "Pharmaceuticals"),
    new Item("Sleeping Tablets", "Base.PillsSleepingTablets", "Pharmaceuticals"),
    new Item("Vitamins", "Base.PillsVitamins", "Pharmaceuticals"),
};

inline const char* medicalFilters[] = {
    "All Medicals",
    "Disinfectants",
    "Herbs",
    "Bandages",
    "Equipment",
    "Pharmaceuticals"
};

inline void RenderMedicalItems() {
    static int filterIndex = 0;
    static int amountSpawn = 1;
    const char* selectedFilter = medicalFilters[filterIndex];

    ImGui::SetCursorPos({ 25, 100 });
    ImGui::BeginChild("##HealthChild", ImVec2(295, 225), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::BeginTable("##ItemsTable", 2, 0);
            ImGui::TableSetupColumn("SpawnButton", ImGuiTableColumnFlags_WidthFixed, 50.0f);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 200.0f);
    
            for (const Base::Item* pItem : vItems)
            {
                if (strcmp(selectedFilter, "All Medicals") == 0 || strcmp(selectedFilter, pItem->Description) == 0)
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
        ImGui::BeginChild("##SelectHealthFilter", ImVec2(180, 45), false, ImGuiWindowFlags_NoScrollbar);
            ImGui::SetNextItemWidth(60.0f);
            ImGui::Combo("Filters", &filterIndex, medicalFilters, IM_ARRAYSIZE(medicalFilters));
        ImGui::EndChild();
        // ImGui::Text("Selected Filter -> %s", selectedFilter);

        ImGui::SetNextItemWidth(160.0f);
        ImGui::InputInt("Amount", &amountSpawn);
        if (amountSpawn < 1)
            amountSpawn = 1; // MIN AMOUNT SPAWN 1
    }
    ImGui::EndGroup();
}