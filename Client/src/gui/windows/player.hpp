#pragma once
// #include "gui_includes.hpp"
// #include "../sdk/KryptopzSDK.h"
// #include "../sdk/KryptopzJava.h"
// #include "../../jvm/calls/player.hpp"
// #include "../../jvm/calls/skills.h"

#include "../../console/console.hpp"
#include "../../sdk/esp_radar.hpp"
#include "../../sdk/kryptopz_java.hpp"
#include "../../sdk/kryptopz_sdk.hpp"

static bool SetDebug = false;

inline void RenderPlayer( ) {
    auto draw = ImGui::GetWindowDrawList( );
    auto pos = ImGui::GetWindowPos( );

    static bool checkbox[10]{ };
    static bool checkbox2[6]{ };

    // static int combobox, sliderscalar = 0, sliderTemperature = 15;
    // const char* combobox_items[5] = { "Admin", "Moderator", "Overseer", "GM", "Observer" };
    /*const char* perkFieldList[] = {
        "Fitness", "Strength", "Sprinting", "Lightfoot", "Nimble", "Sneak", "Axe", "Blunt",
        "SmallBlunt", "LongBlade", "SmallBlade", "Spear", "Maintenance", "Woodwork", "Cooking",
        "Farming", "Doctor", "Electricity", "MetalWelding", "Mechanics", "Tailoring", "Aiming",
        "Reloading", "Fishing", "Trapping", "PlantScavenging"};*/

    draw->AddText(Fonts::medium, 15.0f, ImVec2(pos.x + 25, pos.y + 65), ImColor(1.0f, 1.0f, 1.0f, 0.8f), "Player Settings");

    ImGui::SetCursorPos({25, 92});
    ImGui::BeginChild("##PlayerChild", ImVec2(235, 230), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    {
        // ImGui::BeginDisabled(GAME_STATE != GAME_STATES::IN_GAME);
        try {
            // Cheats pendientes de implementar (no seleccionables hasta ser funcionales)
            ImGui::BeginDisabled( );
            if (ImGui::Checkbox("God Mode", &ESPRadar::bGodMode)) {
                KryptopzSDK::Bindings::Player::CallMethod("setGodMod", ESPRadar::bGodMode);
                KryptopzSDK::Bindings::Player::SetCheatDirect("GOD_MODE", ESPRadar::bGodMode);
            }
            if (ImGui::Checkbox("Health Cheat", &ESPRadar::bHealthCheat)) {
                KryptopzSDK::Bindings::Player::CallMethod("setHealthCheat", ESPRadar::bHealthCheat);
                KryptopzSDK::Bindings::Player::SetCheatDirect("HEALTH", ESPRadar::bHealthCheat);
            }
            if (ImGui::Checkbox("Ghost Mode", &checkbox[1])) {
                KryptopzSDK::Bindings::Player::CallMethod("setGhostMode", checkbox[1]);
                KryptopzSDK::Bindings::Player::SetCheatDirect("INVISIBLE", checkbox[1]);
            }
            if (ImGui::Checkbox("Unlimited Endurance", &checkbox[4])) {
                KryptopzSDK::Bindings::Player::CallMethod("setUnlimitedEndurance", checkbox[4]);
                KryptopzSDK::Bindings::Player::SetCheatDirect("UNLIMITED_ENDURANCE", checkbox[4]);
            }
            if (ImGui::Checkbox("No Clip", &checkbox[2])) {
                KryptopzSDK::Bindings::Player::CallMethod("setNoClip", checkbox[2]);
                KryptopzSDK::Bindings::Player::SetCheatDirect("NO_CLIP", checkbox[2]);
            }
            if (ImGui::Checkbox("Instant Actions", &checkbox[6])) {
                KryptopzSDK::Bindings::Player::CallMethod("setTimedActionInstantCheat", checkbox[6]);
                KryptopzSDK::Bindings::Player::SetCheatDirect("TIMED_ACTION_INSTANT", checkbox[6]);
            }
            if (ImGui::Button("Admin"))
                KryptopzSDK::Bindings::Player::CallMethod("setRole", "admin");
            ImGui::EndDisabled( );

            if (ImGui::Checkbox("Unlimited Carry", &ESPRadar::bUnlimitedCarry)) {
                // Now handled in esp_radar.cpp Update loop
            }
            if (ImGui::Checkbox("Always Headshot", &ESPRadar::bAlwaysHeadshot)) {
                // Now handled in esp_radar.cpp Update loop
            }
            if (ImGui::Checkbox("Always Hit", &ESPRadar::bAlwaysHit)) {
                // Now handled in hook_opengl.cpp (ApplyAlwaysHit)
            }
            if (ImGui::Checkbox("Zombies Ignore", &ESPRadar::bZombiesDontAttack)) {
                // Now handled in hook_opengl.cpp (ApplyZombiesDontAttack)
            }
            if (ImGui::Checkbox("Engine Always On", &ESPRadar::bVehicleAlwaysRun)) {
                // Now handled in hook_opengl.cpp (ApplyVehicleAlwaysRun)
            }
            if (ImGui::Checkbox("Unlimited Ammo", &ESPRadar::bUnlimitedAmmo)) {
                // Now handled in hook_opengl.cpp (ApplyUnlimitedAmmo). Tambien incluye
                // NO-JAM integrado: el arma jammed siempre dispara y nunca se atasca.
            }
            if (ImGui::Checkbox("No Recoil", &ESPRadar::bNoRecoil)) {
                // Now handled in hook_opengl.cpp (ApplyNoRecoil)
            }
            if (ImGui::Checkbox("Silencer MP", &ESPRadar::bSilencerMP)) {
                // Now handled in hook_opengl.cpp (ApplySilencerMP). Silencia tu
                // arma para los demas jugadores (los demas no oyen el disparo);
                // tu propio tiro sigue sonando. Indetectable en MP.
            }
            if (ImGui::Checkbox("Night Vision", &checkbox[5])) {
                KryptopzSDK::Bindings::Player::CallMethod("setWearingNightVisionGoggles", checkbox[5]);
            }
            if (ImGui::Checkbox("Always Day", &ESPRadar::bAlwaysDay)) {
                // Now handled in esp_radar.cpp Update loop
            }

            ImGui::Spacing( );
            ImGui::Separator( );
            if (ImGui::CollapsingHeader("No Bad Moodles", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::Checkbox("No Panic", &ESPRadar::bNoBadMoodlesPanic);
                ImGui::Checkbox("No Stress", &ESPRadar::bNoBadMoodlesStress);
                ImGui::Checkbox("No Boredom", &ESPRadar::bNoBadMoodlesBoredom);
                ImGui::Checkbox("No Unhappi.", &ESPRadar::bNoBadMoodlesUnhappiness);
                ImGui::Checkbox("No Drunk", &ESPRadar::bNoBadMoodlesDrunk);
                ImGui::Checkbox("No Discomfort", &ESPRadar::bNoBadMoodlesDiscomfort);
                ImGui::Checkbox("No Tired", &ESPRadar::bNoBadMoodlesTired);
                ImGui::Checkbox("No Hungry", &ESPRadar::bNoBadMoodlesHungry);
                ImGui::Checkbox("No Thirsty", &ESPRadar::bNoBadMoodlesThirsty);
                ImGui::Checkbox("No Pain", &ESPRadar::bNoBadMoodlesPain);
                ImGui::Checkbox("No Wet", &ESPRadar::bNoBadMoodlesWet);
                ImGui::Checkbox("No Sick", &ESPRadar::bNoBadMoodlesSick);
            }

            ImGui::Spacing( );
            ImGui::Separator( );
            if (ImGui::CollapsingHeader("Optimal Nutrition", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (ImGui::Checkbox("Optimal Calories", &ESPRadar::bOptimalCalories)) {
                    // Now handled in esp_radar.cpp Update loop (ApplyOptimalNutrition)
                }
                if (ESPRadar::bOptimalCalories)
                    ImGui::SliderFloat("Calories Target", &ESPRadar::fOptimalCalories, 0.0f, 3000.0f, "%.0f");
                if (ImGui::Checkbox("Optimal Weight", &ESPRadar::bOptimalWeight)) {
                    // Now handled in esp_radar.cpp Update loop (ApplyOptimalNutrition)
                }
                if (ESPRadar::bOptimalWeight)
                    ImGui::SliderFloat("Weight Target (kg)", &ESPRadar::fOptimalWeight, 35.0f, 150.0f, "%.1f");
            }

            ImGui::Spacing( );
            ImGui::Separator( );
            ImGui::Text("Safe Teleport");
            if (ImGui::Checkbox("Map Teleport (click M)", &ESPRadar::bTeleportArm)) {
                // Destino = clic izquierdo corto sobre UIWorldMap (mapa M); el jugador
                // se mueve smooth hacia alli a fTeleportSpeed tiles/s (ApplyWorldMapTeleport).
                if (!ESPRadar::bTeleportArm)
                    ESPRadar::bTeleportPending = false;
            }
            if (ESPRadar::bTeleportArm)
                ImGui::SliderFloat("Speed (tiles/s)", &ESPRadar::fTeleportSpeed, 1.0f, 19.0f, "%.0f");
            if (ESPRadar::bTeleportArm)
                ImGui::TextDisabled("World: Shift+Left-click on the ground.\nMap M: Left-click without dragging.");
        } catch (...) {
            LOG("Error");
        }
        // ImGui::EndDisabled();

        /*if (ImGui::Checkbox("Ghost Mode", &checkbox[1]))
            KryptopzSDK::Bindings::Player::CallMethod("setGhostMode", checkbox[1]);

        if (ImGui::Checkbox("No Clip", &checkbox[2]))
            KryptopzSDK::Bindings::Player::CallMethod("setNoClip", checkbox[2]);

        if (ImGui::Checkbox("Unlimited Carry", &checkbox[3]))
            KryptopzSDK::Bindings::Player::CallMethod("setUnlimitedCarry", checkbox[3]);

        if (ImGui::Checkbox("Unlimited Endurance", &checkbox[4]))
            KryptopzSDK::Bindings::Player::CallMethod("setUnlimitedEndurance", checkbox[4]);

        if (ImGui::Checkbox("Night Vision", &checkbox[5]))
            KryptopzSDK::Bindings::Player::CallMethod("setWearingNightVisionGoggles", checkbox[5]);

        if (ImGui::Checkbox("Instant Actions", &checkbox[6]))
            KryptopzSDK::Bindings::Player::CallMethod("setTimedActionInstantCheat", checkbox[6]);

        if (ImGui::Checkbox("Hide Weapon Model", &checkbox[7]))
            KryptopzSDK::Bindings::Player::CallMethod("setHideWeaponModel", checkbox[7]);
        ImGui::EndDisabled();

        ImGui::Spacing();ImGui::Spacing();

        ImGui::Text("Cheats");
        if (ImGui::Checkbox("Build Cheat", &checkbox2[0]))
            KryptopzSDK::Bindings::Player::CallMethod("setBuildCheat", checkbox2[0]);

        if (ImGui::Checkbox("Farming Cheat", &checkbox2[1]))
            KryptopzSDK::Bindings::Player::CallMethod("setFarmingCheat", checkbox2[1]);

        if (ImGui::Checkbox("Health Cheat", &checkbox2[2]))
            KryptopzSDK::Bindings::Player::CallMethod("setHealthCheat", checkbox2[2]);

        if (ImGui::Checkbox("Mechanics Cheat", &checkbox2[3]))
            KryptopzSDK::Bindings::Player::CallMethod("setMechanicsCheat", checkbox2[3]);

        if (ImGui::Checkbox("Movables Cheat", &checkbox2[4]))
            KryptopzSDK::Bindings::Player::CallMethod("setMovablesCheat", checkbox2[4]);*/
    }
    ImGui::EndChild( );

#if 0 // Other Settings (oculto, no se usa por ahora)
    draw->AddText(Fonts::medium, 15.0f, ImVec2(pos.x + 285, pos.y + 65), ImColor(1.0f, 1.0f, 1.0f, 0.8f), "Other Settings");
    ImGui::SetCursorPos({285, 92});
    ImGui::BeginGroup( );
    {
        static int perkIndex = 0;
        const char* selectedPerk = perkFieldList[perkIndex];

        // ImGui::Text("GameMode -> %s", GAME_MODE);
        // ImGui::Text("GameDifficulty -> %s", GAME_DIFFICULTY);

        /*if (ImGui::Button("Inventory")) {
            KryptopzSDK::Bindings::Player::GetInventoryItems();
        }*/
        ImGui::SameLine( );
        /*if (ImGui::Button("Java Debug")) {
            KryptopzSDK::Bindings::Player::JavaDebug();
        }*/

        /*if(ImGui::Checkbox("Debug Mode", &SetDebug))
            KryptopzSDK::Bindings::Game::SetDebug(SetDebug);*/

        ImGui::BeginChild("##LevelUpCombo", ImVec2(180, 43), false, ImGuiWindowFlags_NoScrollbar);
        ImGui::SetNextItemWidth(60.0f);
        ImGui::BeginDisabled( ); // Level Up no funcional hasta implementar los botones +/-
        ImGui::Combo("Level Up Skill", &perkIndex, perkFieldList, IM_ARRAYSIZE(perkFieldList));
        ImGui::EndDisabled( );
        ImGui::EndChild( );
        ImGui::SameLine( );
        ImGui::SetCursorPosY(ImGui::GetCursorPosY( ) + 21);
        // if (ImGui::ArrowButton("##left", ImGuiDir_Left))
        // LosePerks(selectedPerk);
        ImGui::SameLine( );
        ImGui::SetCursorPosY(ImGui::GetCursorPosY( ) + 21);
        // if (ImGui::ArrowButton("##right", ImGuiDir_Right))
        // LevelUpPerks(selectedPerk);

        ImGui::Spacing( );

        /*if (ImGui::Combo("Access Level", &combobox, combobox_items, IM_ARRAYSIZE(combobox_items)))
            CallVoidMethodOnPlayer("setAccessLevel", combobox_items);
        ImGui::Text("Access Level -> ", &combobox_items[combobox]);
        ImGui::Text("Access Level -> ", combobox);*/

        /*if (ImGui::Checkbox("Set On Fire", &checkbox2[5]))
            CallVoidMethodOnPlayer("setOnFire", &checkbox2[5]);*/

        /*ImGui::SliderInt("Temperature", &sliderTemperature, 15, 65, "%d%", ImGuiSliderFlags_NoInput);
        if (ImGui::Button("Set"))
            CallVoidMethodOnPlayer("setTemperature", &sliderTemperature);
        ImGui::Text("Debug Temperature -> ", sliderTemperature);*/

        /*sLocation Location = { 0, 0, 0 };
        if (ImGui::Button("Update Location"))
            Location = GetLocation();
        ImGui::Text("Debug Position -> %s - %s - %s", Location.x, Location.y, Location.z);

        ImGui::BeginChild("##TorchChild", ImVec2(250, 32), false, ImGuiWindowFlags_NoScrollbar);
            static float sliderTorchDist = 0.06f;
            ImGui::SetNextItemWidth(60.0f);
            if (ImGui::SliderFloat("MaxSpeed", &sliderTorchDist, 0, 300, "%.1f", ImGuiSliderFlags_NoInput))
            {
                const jclass isoPlayerClass = javaGlobals.classes.isoPlayerClass;
                const jmethodID TorchDistmethodId = javaGlobals.g_jniEnv->GetMethodID(isoPlayerClass, "setMoveSpeed", "(F)V");
                javaGlobals.g_jniEnv->CallVoidMethod(isoPlayerClass, TorchDistmethodId, sliderTorchDist);

                //mpTorchDistValue = javaGlobals.g_jniEnv->GetFloatField(isoPlayerClass, TorchDistmethodId);
                //javaGlobals.g_jniEnv->SetFloatField(isoPlayerClass, TorchDistmethodId, static_cast<jfloat>(sliderTorchDist));
            }
        ImGui::EndChild();
        ImGui::Text("Debug Dist -> %.2f", mpTorchDistValue);

        if (ImGui::Checkbox("Toggle Torch Cone", &checkbox2[5]))
        {
            const jclass isoPlayerClass = javaGlobals.classes.isoPlayerClass;
            const jfieldID methodId = javaGlobals.g_jniEnv->GetFieldID(isoPlayerClass, "mpTorchCone", "Z");
            mpTorchConeValue = javaGlobals.g_jniEnv->GetBooleanField(isoPlayerClass, methodId);
            javaGlobals.g_jniEnv->SetBooleanField(isoPlayerClass, methodId, static_cast<jboolean>(checkbox2[5]));
        }
        ImGui::Text("Debug Cone -> %s", mpTorchConeValue ? "True" : "False");

        if (ImGui::Button("Update Kills"))
        {
            const jclass isoPlayerClass = javaGlobals.classes.isoPlayerClass;
            const jmethodID TorchDistmethodId = javaGlobals.g_jniEnv->GetMethodID(isoPlayerClass, "setZombieKills", "(I)V");
            javaGlobals.g_jniEnv->CallVoidMethod(isoPlayerClass, TorchDistmethodId, 5000);
        }*/
    }
    ImGui::EndGroup( );
#endif
}
