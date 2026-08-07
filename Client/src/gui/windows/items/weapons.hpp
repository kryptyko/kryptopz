#pragma once
#include "../../../includes.h"
#include "../../../jvm/game/item.h"
#include <iostream>
#include <vector>

using namespace Base;

inline std::vector<Weapon*> vWeapons = {
    // Rifles
    new Weapon("M16", "Base.AssaultRifle", "Base.556Box", "Rifles"),
    new Weapon("M14", "Base.AssaultRifle2", "Base.308Box", "Rifles"),
    new Weapon("MSR700", "Base.VarmintRifle", "Base.223Box", "Rifles"),
    new Weapon("MSR788", "Base.HuntingRifle", "Base.308Box", "Rifles"),

    // Shotguns
    new Weapon("Double Barrel", "Base.DoubleBarrelShotgun", "Base.ShotgunShellsBox", "Shotguns"),
    new Weapon("Sawed D-Barrel", "Base.DoubleBarrelShotgunSawnoff", "Base.ShotgunShellsBox", "Shotguns"),
    new Weapon("JS2000", "Base.Shotgun", "Base.ShotgunShellsBox", "Shotguns"),
    new Weapon("Sawed JS2000", "Base.ShotgunSawnoff", "Base.ShotgunShellsBox", "Shotguns"),

    // Handguns
    new Weapon("D-E Pistol", "Base.Pistol3", "Base.Bullets44Box", "Handguns"),
    new Weapon("M1911", "Base.Pistol2", "Base.Bullets45Box", "Handguns"),
    new Weapon("M36 Revolver", "Base.Revolver_Short", "Base.Bullets38Box", "Handguns"),
    new Weapon("M625 Revolver", "Base.Revolver", "Base.Bullets45Box", "Handguns"),
    new Weapon("M9 Pistol", "Base.Pistol", "Base.Bullets9mmBox", "Handguns"),
    new Weapon("Magnum", "Base.Revolver_Long", "Base.Bullets44Box", "Handguns"),

    // Melee
    new Weapon("Katana", "Base.Katana", "", "Melee"),
    new Weapon("Machete", "Base.Machete", "", "Melee"),
    new Weapon("Hunting Knife", "Base.HuntingKnife", "", "Melee"),
    new Weapon("Hunting Spear", "Base.SpearHuntingKnife", "", "Melee"),
    new Weapon("Nightstick", "Base.Nightstick", "", "Melee"),
    new Weapon("Metal Bar", "Base.MetalBar", "", "Melee"),
    new Weapon("Baseball Bat", "Base.BaseballBat", "", "Melee"),
    new Weapon("Spiked Bat", "Base.BaseballBatNails", "", "Melee"),
    new Weapon("Axe", "Base.Axe", "", "Melee"),
    new Weapon("Hand Axe", "Base.HandAxe", "", "Melee"),
    new Weapon("Hammer", "Base.Hammer", "", "Melee"),

    // Explosives
    new Weapon("Molotov", "Base.Molotov", "", "Explosives"),
    new Weapon("Aerosol Bomb", "Base.AerosolBomb", "", "Explosives"),
    new Weapon("Fire Bomb", "Base.FlameBomb", "", "Explosives"),
    new Weapon("Pipe Bomb", "Base.PipeBomb", "", "Explosives"),
    new Weapon("Smoke Bomb", "Base.SmokeBomb", "", "Explosives"),
    new Weapon("Noise Maker", "Base.NoiseTrap", "", "Explosives"),
};

inline const char* weaponFilters[] = {
    "All Weapons",
    "Rifles",
    "Shotguns",
    "Handguns",
    "Melee",
    "Explosives"
};

inline void RenderWeaponItems() {
    static int filterIndex = 0;
    static int amountSpawn = 1;
    const char* selectedFilter = weaponFilters[filterIndex];

    ImGui::SetCursorPos({ 25, 100 });
    ImGui::BeginChild("WeaponsChild", ImVec2(295, 225), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::BeginTable("##WeaponsTable", 3, 0);
            ImGui::TableSetupColumn("SpawnButton", ImGuiTableColumnFlags_WidthFixed, 45.0f);
            ImGui::TableSetupColumn("AmmoButton", ImGuiTableColumnFlags_WidthFixed, 45.0f);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 180.0f);
    
            for (const Base::Weapon* pWeapon : vWeapons)
            {
                if (strcmp(selectedFilter, "All Weapons") == 0 || strcmp(selectedFilter, pWeapon->Description) == 0)
                {
                    ImGui::TableNextRow();

                    ImGui::TableSetColumnIndex(0);
                    if (ImGui::Button(("Spawn##" + std::string(pWeapon->Id)).c_str()))
                        Base::Weapon::Spawn(pWeapon->Id, amountSpawn);

                    if(strcmp(pWeapon->AmmoId, "") != 0)
                    {
                        ImGui::TableSetColumnIndex(1);
                        if (ImGui::Button(("Ammo##" + std::string(pWeapon->Id)).c_str()))
                            Base::Weapon::SpawnAmmo(pWeapon->AmmoId, amountSpawn);

                        ImGui::TableSetColumnIndex(2);
                        ImGui::Text("%s", pWeapon->Name);
                    } else
                    {
                        ImGui::TableSetColumnIndex(2);
                        ImGui::Text("%s", pWeapon->Name);
                    }
                }
            }
        ImGui::EndTable();
        ImGui::Spacing(); ImGui::Spacing();
    ImGui::EndChild();

    ImGui::SetCursorPos({ 330, 100 });
    ImGui::BeginGroup(); {
        ImGui::BeginChild("##SelectWeaponFilter", ImVec2(180, 45), false, ImGuiWindowFlags_NoScrollbar);
            ImGui::SetNextItemWidth(60.0f);
            ImGui::Combo("Filters", &filterIndex, weaponFilters, IM_ARRAYSIZE(weaponFilters));
        ImGui::EndChild();
        // ImGui::Text("Selected Filter -> %s", selectedFilter);

        ImGui::SetNextItemWidth(160.0f);
        ImGui::InputInt("Amount", &amountSpawn);
        if (amountSpawn < 1)
            amountSpawn = 1; // MIN AMOUNT SPAWN 1
    }
    ImGui::EndGroup();
}