#pragma once
#include "../../dependencies/imgui/imgui.h"

#include "items/ammo.hpp"
#include "items/health.hpp"
#include "items/weapons.hpp"
#include "items/books.hpp"
#include "items/tools.hpp"
#include "items/clothes.hpp"
#include "items/food.hpp"
#include "items/misc.hpp"

enum Itemheads {
    Weapons,
    Health,
    Ammo,
    Food,
    Books,
    Tools,
    Misc,
    Clothes,
    ModsItem,
};

inline void RenderItems() {
    auto draw = ImGui::GetWindowDrawList();
    auto pos = ImGui::GetWindowPos();
    auto size = ImGui::GetWindowSize();
    static Itemheads ItemHeadSelected = Itemheads::Weapons;

    draw->AddRectFilled(ImVec2(pos.x, pos.y + 50), ImVec2(pos.x + size.x, pos.y + 85), ImColor(24, 24, 24));

    ImGui::SetCursorPos({ 25, 58 });
        if (elements::tab("Weapons", ItemHeadSelected == Itemheads::Weapons)) ItemHeadSelected = Itemheads::Weapons;
        ImGui::SameLine();
        if (elements::tab("Health", ItemHeadSelected == Itemheads::Health)) ItemHeadSelected = Itemheads::Health;
        ImGui::SameLine();
        if (elements::tab("Food", ItemHeadSelected == Itemheads::Food)) ItemHeadSelected = Itemheads::Food;
        ImGui::SameLine();
        if (elements::tab("Ammo", ItemHeadSelected == Itemheads::Ammo)) ItemHeadSelected = Itemheads::Ammo;
        /*ImGui::SameLine();
        if (elements::tab("Clothes", ItemHeadSelected == Itemheads::Clothes)) ItemHeadSelected = Itemheads::Clothes;*/
        ImGui::SameLine();
        if (elements::tab("Books", ItemHeadSelected == Itemheads::Books)) ItemHeadSelected = Itemheads::Books;
        /*ImGui::SameLine();
        if (elements::tab("Tools", ItemHeadSelected == Itemheads::Tools)) ItemHeadSelected = Itemheads::Tools;*/
        ImGui::SameLine();
        if (elements::tab("Misc", ItemHeadSelected == Itemheads::Misc)) ItemHeadSelected = Itemheads::Misc;

        /*ImGui::SameLine();
        if (elements::tab("Mod Items", ItemHeadSelected == Itemheads::ModsItem)) ItemHeadSelected = Itemheads::ModsItem;*/

    switch (ItemHeadSelected) {
        case Itemheads::Weapons:
            RenderWeaponItems();
            break;
        case Itemheads::Health:
            RenderMedicalItems();
            break;
        case Itemheads::Food:
            RenderFoodItems();
            break;
        case Itemheads::Clothes:
            RenderClothesItems();
            break;
        case Itemheads::Books:
            RenderBookItems();
            break;
        case Itemheads::Tools:
            RenderToolsItems();
            break;
        case Itemheads::Ammo:
            RenderAmmoItems();
            break;
        case Itemheads::Misc:
            RenderMiscItems();
            break;
        default: ;
    }
}
