#pragma once
#include "../../../includes.h"
#include "../../../jvm/game/item.h"
#include <iostream>
#include <vector>
#include <string>

using namespace Base;

inline std::vector<Item*> vMiscItems = {
    // Top
    new Item("Splint", "Base.Splint", "Bandages"),
};

inline const char* miscFilters[] = {
    "All Misc",
};

inline std::string inputText = "";

inline void RenderMiscItems() {
    static int amountSpawn = 1;

    ImGui::SetCursorPos({ 25, 100 });
    ImGui::BeginGroup(); {
        ImGui::BeginChild("##SelectMiscFilter", ImVec2(325, 22), false, ImGuiWindowFlags_NoScrollbar);
            // ImGui InputText expects a mutable char array
            char buffer[256]; // Adjust the buffer size as needed
            strncpy(buffer, inputText.c_str(), sizeof(buffer));
            buffer[sizeof(buffer) - 1] = '\0'; // Ensure null-terminated
        
            ImGui::SetNextItemWidth(200.0f);
            if (ImGui::InputTextWithHint("Custom Item", "Base.Apple", buffer, sizeof(buffer)))
                inputText = buffer;
        ImGui::EndChild();

        ImGui::SetNextItemWidth(200.0f);
        ImGui::InputInt("Amount", &amountSpawn);
        if (amountSpawn < 1)
            amountSpawn = 1; // MIN AMOUNT SPAWN 1
        
        if (ImGui::Button("Spawn"))
        {
            if (javaGlobals.g_javaVm == nullptr || javaGlobals.g_jniEnv == nullptr ||
                javaGlobals.instances.g_inventoryInstance == nullptr || javaGlobals.methods.addItemMethodId == nullptr)
            {
                CleanupJavaVM();
                InitializeJavaVM();
            }

            if (javaGlobals.instances.g_inventoryInstance != nullptr && javaGlobals.methods.addItemMethodId != nullptr)
            {
                jstring itemNameJString = javaGlobals.g_jniEnv->NewStringUTF(const_cast<const char*>(buffer));
                javaGlobals.g_jniEnv->CallObjectMethod(javaGlobals.instances.g_inventoryInstance, javaGlobals.methods.addItemMethodId, itemNameJString, amountSpawn);
                javaGlobals.g_jniEnv->DeleteLocalRef(itemNameJString);
            }
        }
    }
    ImGui::EndGroup();
}