#pragma once
#include "../../../includes.h"
#include "../../../jvm/game/item.h"
#include <iostream>
#include <vector>

using namespace Base;

inline std::vector<Item*> vFoodItems = {
    // Prepared
    new Item("Boiled Egg", "Base.EggBoiled", "Prepared"),
    new Item("Beans Bowl", "Base.BeanBowl", "Prepared"),
    new Item("Cereal Bowl", "Base.CerealBowl", "Prepared"),
    new Item("Oatmeal Bowl", "Base.Oatmeal", "Prepared"),
    new Item("Pasta Bowl", "Base.PastaBowl", "Prepared"),
    new Item("Rice Bowl", "Base.RiceBowl", "Prepared"),
    new Item("Soup Bowl", "Base.SoupBowl", "Prepared"),
    new Item("Stew Bowl", "Base.StewBowl", "Prepared"),
    new Item("Pizza", "Base.Pizza", "Prepared"),
    new Item("Omelette", "Base.EggOmelette", "Prepared"),
    new Item("Maki", "Base.Maki", "Prepared"),
    new Item("Cake Slice", "Base.CakeSlice", "Prepared"),
    new Item("Fried Shrimp", "Base.ShrimpFiredCraft", "Prepared"),
    new Item("Muffin", "Base.MuffinGeneric", "Prepared"),

    // Canned
    new Item("Canned Beans", "Base.TinnedBeans", "Canned"),
    new Item("Canned Carrots", "Base.CannedCarrots2", "Canned"),
    new Item("Canned Chili", "Base.CannedChili", "Canned"),
    new Item("Canned Corn", "Base.CannedCorn", "Canned"),
    new Item("Canned Beef", "Base.CannedCornedBeef", "Canned"),
    new Item("Canned Peaches", "Base.CannedPeaches", "Canned"),
    new Item("Canned Peas", "Base.CannedPeas", "Canned"),
    new Item("Canned Pineapple", "Base.CannedPineapple", "Canned"),
    new Item("Canned Potato", "Base.CannedPotato2", "Canned"),
    new Item("Canned Sardines", "Base.CannedSardines", "Canned"),
    new Item("Canned Tomato", "Base.CannedTomato2", "Canned"),
    new Item("Canned Tuna", "Base.TunaTin", "Canned"),
    new Item("Canned Dog Food", "Base.DogFood", "Canned"),
    new Item("Canned Milk", "Base.CannedMilk", "Canned"),
    new Item("Canned Fruit", "Base.CannedFruitBeverage", "Canned"),

    // Protein
    new Item("Bacon", "farming.Bacom", "Protein"),
    new Item("Chicken", "Base.Chicken", "Protein"),
    new Item("Egg", "Base.Egg", "Protein"),
    new Item("Ham", "Base.Ham", "Protein"),
    new Item("Mutton Chop", "Base.MuttonChop", "Protein"),
    new Item("Salami", "Base.Salami", "Protein"),
    new Item("Sausage", "Base.Sausage", "Protein"),
    new Item("Steak", "Base.Steak", "Protein"),

    // Drinks
    new Item("Water Bottle", "Base.WaterBottleFull", "Drinks"),
    new Item("Beer", "Base.BeerBottle", "Drinks"),
    new Item("Juice Box", "Base.JuiceBox", "Drinks"),
    new Item("Milk", "Base.Milk", "Drinks"),
    new Item("Orange Soda", "Base.PopBottle", "Drinks"),
    new Item("Soda Can", "Base.Pop2", "Drinks"),
    new Item("Red Wine", "Base.", "Drinks"),
    
    // Fruits
    new Item("Apple", "Base.Apple", "Fruits"),
    new Item("Banana", "Base.Banana", "Fruits"),
    new Item("Berries", "Base.BerryGeneric1", "Fruits"),
    new Item("Grapes", "Base.Grapes", "Fruits"),
    new Item("Cherry", "Base.Cherry", "Fruits"),
    new Item("Lemon", "Base.Lemon", "Fruits"),
    new Item("Lime", "Base.Lime", "Fruits"),
    new Item("Mango", "Base.Mango", "Fruits"),
    new Item("Orange", "Base.Orange", "Fruits"),
    new Item("Pear", "Base.Pear", "Fruits"),
    new Item("Watermelon", "Base.Watermelon", "Fruits"),
    new Item("Watermelon Slice", "Base.WatermelonSliced", "Fruits"),

    // Vegetables
    new Item("Bell Pepper", "Base.BellPepper", "Vegetables"),
    new Item("Broccoli", "Base.Broccoli", "Vegetables"),
    new Item("Carrots", "Base.Carrots", "Vegetables"),
    new Item("Cabbage", "Base.Cabbage", "Vegetables"),
    new Item("Corn", "Base.Corn", "Vegetables"),
    new Item("Lettuce", "Base.Lettuce", "Vegetables"),
    new Item("Tomato", "Base.Tomato", "Vegetables"),

    // Sweets
    new Item("Cupcake", "Base.Cupcake", "Sweets"),
    new Item("Candy Cane", "Base.Candycane", "Sweets"),
    new Item("Ice Cream", "Base.Icecream", "Sweets"),
    new Item("Gummy Bears", "Base.GummyBears", "Sweets"),
    new Item("Lollipop", "Base.Lollipop", "Sweets"),
    new Item("Cake", "Base.CakeSlice", "Sweets"),
    new Item("Pie Slice", "Base.PieApple", "Sweets"),
};

inline const char* foodFilters[] = {
    "All Food",
    "Prepared",
    "Canned",
    "Drinks",
    "Protein",
    "Fruits",
    "Vegetables",
    "Sweets"
};

inline void RenderFoodItems() {
    static int filterIndex = 0;
    static int amountSpawn = 1;
    const char* selectedFilter = foodFilters[filterIndex];

    ImGui::SetCursorPos({ 25, 100 });
    ImGui::BeginChild("##FoodChild", ImVec2(295, 225), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::BeginTable("##ItemsTable", 2, 0);
            ImGui::TableSetupColumn("SpawnButton", ImGuiTableColumnFlags_WidthFixed, 50.0f);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 200.0f);
    
            for (const Base::Item* pItem : vFoodItems)
            {
                if (strcmp(selectedFilter, "All Food") == 0 || strcmp(selectedFilter, pItem->Description) == 0)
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
        ImGui::BeginChild("##SelectFoodFilter", ImVec2(180, 45), false, ImGuiWindowFlags_NoScrollbar);
            ImGui::SetNextItemWidth(60.0f);
            ImGui::Combo("Filters", &filterIndex, foodFilters, IM_ARRAYSIZE(foodFilters));
        ImGui::EndChild();
        // ImGui::Text("Selected Filter -> %s", selectedFilter);

        ImGui::SetNextItemWidth(160.0f);
        ImGui::InputInt("Amount", &amountSpawn);
        if (amountSpawn < 1)
            amountSpawn = 1; // MIN AMOUNT SPAWN 1
    }
    ImGui::EndGroup();
}