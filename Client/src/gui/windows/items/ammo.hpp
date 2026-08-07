#pragma once
#include "../../../includes.h"
#include "../../../jvm/game/item.h"
#include <iostream>
#include <vector>

using namespace Base;

inline std::vector<Item*> vAmmo = {
    // Ammo Boxes
    new Item(".223 Box", "Base.223Box", "Boxes"),
    new Item(".308 Box", "Base.308Box", "Boxes"),
    new Item(".38 Special", "Base.Bullets38Box", "Boxes"),
    new Item(".44 Magnum", "Base.Bullets44Box", "Boxes"),
    new Item(".45 Auto", "Base.Bullets45Box", "Boxes"),
    new Item("5.56mm Box", "Base.556Box", "Boxes"),
    new Item("9mm Box", "Base.Bullets9mmBox", "Boxes"),
    new Item("Shotgun Box", "Base.ShotgunShellsBox", "Boxes"),

    // Ammo Rounds
    new Item(".223 Round", "Base.223Bullets", "Rounds"),
    new Item(".308 Round", "Base.308Bullets", "Rounds"),
    new Item(".38 Round", "Base.Bullets38", "Rounds"),
    new Item(".44 Round", "Base.Bullets44", "Rounds"),
    new Item(".45 Round", "Base.Bullets45", "Rounds"),
    new Item("5.56mm Round", "Base.556Bullets", "Rounds"),
    new Item("9mm Round", "Base.Bullets9mm", "Rounds"),
    new Item("Shotgun Round", "Base.ShotgunShells", "Rounds"),

    // Magazines
    new Item("M9 Mag", "Base.9mmClip", "Mags"),
    new Item("M1911 Mag", "Base.45Clip", "Mags"),
    new Item("D-E Mag", "Base.44Clip", "Mags"),
    new Item("MSR700 Mag", "Base.223Clip", "Mags"),
    new Item("MSR788 Mag", "Base.308Clip", "Mags"),
    new Item("M16 Mag", "Base.556Clip", "Mags"),
    new Item("M14 Mag", "Base.M14Clip", "Mags"),
};

inline const char* ammoFilters[] = {
    "All Ammo",
    "Boxes",
    "Rounds",
    "Mags",
};

inline void RenderAmmoItems() {
    static int filterIndex = 0;
    static int amountSpawn = 1;
    const char* selectedFilter = ammoFilters[filterIndex];
    
    ImGui::SetCursorPos({ 25, 100 });
        ImGui::BeginChild("AmmoChild", ImVec2(275, 225), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::BeginTable("##AmmoTable", 2, 0);
            ImGui::TableSetupColumn("Button", ImGuiTableColumnFlags_WidthFixed, 50.0f);
            ImGui::TableSetupColumn("Name");
    
            for (size_t i = 0; i < vAmmo.size(); ++i) {
                Base::Item* pAmmo = vAmmo[i];
                if (strcmp(selectedFilter, "All Ammo") == 0 || strcmp(selectedFilter, pAmmo->Description) == 0)
                {
                    ImGui::TableNextRow();

                    ImGui::TableSetColumnIndex(0);
                    if (ImGui::Button(("Spawn##" + std::string(pAmmo->Id)).c_str()))
                        pAmmo->Spawn(pAmmo->Id, amountSpawn);

                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%s", pAmmo->Name);
                }
            }
        ImGui::EndTable();
    ImGui::EndChild();

    ImGui::SetCursorPos({ 310, 100 });
    ImGui::BeginGroup(); {
        ImGui::BeginChild("##SelectHealthFilter", ImVec2(180, 45), false, ImGuiWindowFlags_NoScrollbar);
        ImGui::SetNextItemWidth(60.0f);
        ImGui::Combo("Filters", &filterIndex, ammoFilters, IM_ARRAYSIZE(ammoFilters));
        ImGui::EndChild();

        ImGui::SetNextItemWidth(160.0f);
        ImGui::InputInt("Amount", &amountSpawn);
        if (amountSpawn < 1)
            amountSpawn = 1; // MIN AMOUNT SPAWN 1
    }
    ImGui::EndGroup();
}