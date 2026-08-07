#pragma once
#include "../../../includes.h"
#include "../../../jvm/game/item.h"
#include <iostream>
#include <vector>

using namespace Base;

inline std::vector<Item*> vBooksItems = {
    // Skill Books
    // new Item("Blacksmith Vol. 1Future", "Base.BookBlacksmith1", "Skill Books"),
    // new Item("Blacksmith Vol. 2Future", "Base.BookBlacksmith2", "Skill Books"),
    // new Item("Blacksmith Vol. 3Future", "Base.BookBlacksmith3", "Skill Books"),
    // new Item("Blacksmith Vol. 4Future", "Base.BookBlacksmith4", "Skill Books"),
    // new Item("Blacksmith Vol. 5Future", "Base.BookBlacksmith5", "Skill Books"),
    new Item("Carpentry Vol. 1", "Base.BookCarpentry1", "Skill Books"),
    new Item("Carpentry Vol. 2", "Base.BookCarpentry2", "Skill Books"),
    new Item("Carpentry Vol. 3", "Base.BookCarpentry3", "Skill Books"),
    new Item("Carpentry Vol. 4", "Base.BookCarpentry4", "Skill Books"),
    new Item("Carpentry Vol. 5", "Base.BookCarpentry5", "Skill Books"),
    new Item("Cooking Vol. 1", "Base.BookCooking1", "Skill Books"),
    new Item("Cooking Vol. 2", "Base.BookCooking2", "Skill Books"),
    new Item("Cooking Vol. 3", "Base.BookCooking3", "Skill Books"),
    new Item("Cooking Vol. 4", "Base.BookCooking4", "Skill Books"),
    new Item("Cooking Vol. 5", "Base.BookCooking5", "Skill Books"),
    new Item("Electrician Vol. 1", "Base.BookElectrician1", "Skill Books"),
    new Item("Electrician Vol. 2", "Base.BookElectrician2", "Skill Books"),
    new Item("Electrician Vol. 3", "Base.BookElectrician3", "Skill Books"),
    new Item("Electrician Vol. 4", "Base.BookElectrician4", "Skill Books"),
    new Item("Electrician Vol. 5", "Base.BookElectrician5", "Skill Books"),
    new Item("Farming Vol. 1", "Base.BookFarming1", "Skill Books"),
    new Item("Farming Vol. 2", "Base.BookFarming2", "Skill Books"),
    new Item("Farming Vol. 3", "Base.BookFarming3", "Skill Books"),
    new Item("Farming Vol. 4", "Base.BookFarming4", "Skill Books"),
    new Item("Farming Vol. 5", "Base.BookFarming5", "Skill Books"),
    new Item("First Aid Vol. 1", "Base.BookFirstAid1", "Skill Books"),
    new Item("First Aid Vol. 2", "Base.BookFirstAid2", "Skill Books"),
    new Item("First Aid Vol. 3", "Base.BookFirstAid3", "Skill Books"),
    new Item("First Aid Vol. 4", "Base.BookFirstAid4", "Skill Books"),
    new Item("First Aid Vol. 5", "Base.BookFirstAid5", "Skill Books"),
    new Item("Fishing Vol. 1", "Base.BookFishing1", "Skill Books"),
    new Item("Fishing Vol. 2", "Base.BookFishing2", "Skill Books"),
    new Item("Fishing Vol. 3", "Base.BookFishing3", "Skill Books"),
    new Item("Fishing Vol. 4", "Base.BookFishing4", "Skill Books"),
    new Item("Fishing Vol. 5", "Base.BookFishing5", "Skill Books"),
    new Item("Foraging Vol. 1", "Base.BookForaging1", "Skill Books"),
    new Item("Foraging Vol. 2", "Base.BookForaging2", "Skill Books"),
    new Item("Foraging Vol. 3", "Base.BookForaging3", "Skill Books"),
    new Item("Foraging Vol. 4", "Base.BookForaging4", "Skill Books"),
    new Item("Foraging Vol. 5", "Base.BookForaging5", "Skill Books"),
    new Item("Mechanics Vol. 1", "Base.BookMechanic1", "Skill Books"),
    new Item("Mechanics Vol. 2", "Base.BookMechanic2", "Skill Books"),
    new Item("Mechanics Vol. 3", "Base.BookMechanic3", "Skill Books"),
    new Item("Mechanics Vol. 4", "Base.BookMechanic4", "Skill Books"),
    new Item("Mechanics Vol. 5", "Base.BookMechanic5", "Skill Books"),
    new Item("Metalwork Vol. 1", "Base.BookMetalWelding1", "Skill Books"),
    new Item("Metalwork Vol. 2", "Base.BookMetalWelding2", "Skill Books"),
    new Item("Metalwork Vol. 3", "Base.BookMetalWelding3", "Skill Books"),
    new Item("Metalwork Vol. 4", "Base.BookMetalWelding4", "Skill Books"),
    new Item("Metalwork Vol. 5", "Base.BookMetalWelding5", "Skill Books"),
    new Item("Tailoring Vol. 1", "Base.BookTailoring1", "Skill Books"),
    new Item("Tailoring Vol. 2", "Base.BookTailoring2", "Skill Books"),
    new Item("Tailoring Vol. 3", "Base.BookTailoring3", "Skill Books"),
    new Item("Tailoring Vol. 4", "Base.BookTailoring4", "Skill Books"),
    new Item("Tailoring Vol. 5", "Base.BookTailoring5", "Skill Books"),
    new Item("Trapping Vol. 1", "Base.BookTrapping1", "Skill Books"),
    new Item("Trapping Vol. 2", "Base.BookTrapping2", "Skill Books"),
    new Item("Trapping Vol. 3", "Base.BookTrapping3", "Skill Books"),
    new Item("Trapping Vol. 4", "Base.BookTrapping4", "Skill Books"),
    new Item("Trapping Vol. 5", "Base.BookTrapping5", "Skill Books"),

    // Magazines
    new Item("Angler USA Magazine Vol. 1", "Base.FishingMag1", "Magazines"),
    new Item("Angler USA Magazine Vol. 2", "Base.FishingMag2", "Magazines"),
    new Item("Electronics Magazine Vol. 1", "Base.ElectronicsMag1", "Magazines"),
    new Item("Electronics Magazine Vol. 2", "Base.ElectronicsMag2", "Magazines"),
    new Item("Electronics Magazine Vol. 3", "Base.ElectronicsMag3", "Magazines"),
    new Item("Electronics Magazine Vol. 4", "Base.ElectronicsMag5", "Magazines"),
    new Item("Engineer Magazine Vol. 1", "Base.EngineerMagazine1", "Magazines"),
    new Item("Engineer Magazine Vol. 2", "Base.EngineerMagazine2", "Magazines"),
    new Item("Good Cooking Magazine Vol. 1", "Base.CookingMag1", "Magazines"),
    new Item("Good Cooking Magazine Vol. 2", "Base.CookingMag2", "Magazines"),
    new Item("Guerilla Radio Vol. 1", "Radio.RadioMag1", "Magazines"),
    new Item("Guerilla Radio Vol. 2", "Radio.RadioMag2", "Magazines"),
    new Item("Guerilla Radio Vol. 3", "Radio.RadioMag3", "Magazines"),
    new Item("How to Use Generators", "Base.ElectronicsMag4", "Magazines"),
    new Item("Laines Auto Manual - Standard Models", "Base.MechanicMag1", "Magazines"),
    new Item("Laines Auto Manual - Commercial Models", "Base.MechanicMag2", "Magazines"),
    new Item("Laines Auto Manual - Performance Models", "Base.MechanicMag3", "Magazines"),
    new Item("The Farming Magazine", "Base.FarmingMag1", "Magazines"),
    new Item("The Herbalist", "Base.HerbalistMag", "Magazines"),
    new Item("The Hunter Magazine Vol. 1", "Base.HuntingMag1", "Magazines"),
    new Item("The Hunter Magazine Vol. 2", "Base.HuntingMag2", "Magazines"),
    new Item("The Hunter Magazine Vol. 3", "Base.HuntingMag3", "Magazines"),
    new Item("The Metalwork Magazine Vol. 1", "Base.MetalworkMag1", "Magazines"),
    new Item("The Metalwork Magazine Vol. 2", "Base.MetalworkMag2", "Magazines"),
    new Item("The Metalwork Magazine Vol. 3", "Base.MetalworkMag3", "Magazines"),
    new Item("The Metalwork Magazine Vol. 4", "Base.MetalworkMag4", "Magazines"),

    // Maps
    new Item("March Ridge Map", "Base.MarchRidgeMap", "Maps"),
    new Item("Muldraugh Map", "Base.MuldraughMap", "Maps"),
    new Item("Riverside Map", "Base.RiversideMap", "Maps"),
    new Item("Rosewood Map", "Base.RosewoodMap", "Maps"),
    new Item("West Point Map", "Base.WestPointMap", "Maps"),
    new Item("Louisville Map 1", "Base.LouisvilleMap1", "Maps"),
    new Item("Louisville Map 2", "Base.LouisvilleMap2", "Maps"),
    new Item("Louisville Map 3", "Base.LouisvilleMap3", "Maps"),
    new Item("Louisville Map 4", "Base.LouisvilleMap4", "Maps"),
    new Item("Louisville Map 5", "Base.LouisvilleMap5", "Maps"),
    new Item("Louisville Map 6", "Base.LouisvilleMap6", "Maps"),
    new Item("Louisville Map 7", "Base.LouisvilleMap7", "Maps"),
    new Item("Louisville Map 8", "Base.LouisvilleMap8", "Maps"),
    new Item("Louisville Map 9", "Base.LouisvilleMap9", "Maps"),

    // Leisure
    new Item("Book", "Base.Book", "Leisure"),
    new Item("Comic", "Base.ComicBook", "Leisure"),
    new Item("Magazone", "Base.Magazine", "Leisure"),
    new Item("HottieZ", "Base.HottieZ", "Leisure"),
    new Item("Newspaper", "Base.Newspaper", "Leisure"),
    new Item("TV Magazine", "Base.TVMagazine", "Leisure"),
};

inline const char* booksFilters[] = {
    "All Books",
    "Skill Books",
    "Maps",
    "Magazines",
    "Leisure",
};

inline void RenderBookItems() {
    static int filterIndex = 0;
    static int amountSpawn = 1;
    const char* selectedFilter = booksFilters[filterIndex];

    ImGui::SetCursorPos({ 25, 100 });
    ImGui::BeginChild("##BooksChild", ImVec2(295, 225), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::BeginTable("##ItemsTable", 2, 0);
            ImGui::TableSetupColumn("SpawnButton", ImGuiTableColumnFlags_WidthFixed, 50.0f);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 200.0f);
    
            for (const Base::Item* pItem : vBooksItems)
            {
                if (strcmp(selectedFilter, "All Books") == 0 || strcmp(selectedFilter, pItem->Description) == 0)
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
        ImGui::BeginChild("##SelectBooksFilter", ImVec2(180, 45), false, ImGuiWindowFlags_NoScrollbar);
            ImGui::SetNextItemWidth(60.0f);
            ImGui::Combo("Filters", &filterIndex, booksFilters, IM_ARRAYSIZE(booksFilters));
        ImGui::EndChild();

        ImGui::SetNextItemWidth(160.0f);
        ImGui::InputInt("Amount", &amountSpawn);
        if (amountSpawn < 1)
            amountSpawn = 1; // MIN AMOUNT SPAWN 1
    }
    ImGui::EndGroup();
}