#pragma once
// #include "gui_includes.hpp"
// #include "../sdk/KryptopzSDK.h"
// #include "../sdk/KryptopzJava.h"

#include "../../console/console.hpp"
#include "../../sdk/esp_radar.hpp"
#include "../../sdk/kryptopz_java.hpp"
#include "../../sdk/kryptopz_sdk.hpp"

inline void RenderRender( ) {
    auto draw = ImGui::GetWindowDrawList( );
    auto pos = ImGui::GetWindowPos( );

    draw->AddText(Fonts::medium, 15.0f, ImVec2(pos.x + 25, pos.y + 65), ImColor(1.0f, 1.0f, 1.0f, 0.8f), "Render Settings");

    ImGui::SetCursorPos({25, 92});
    ImGui::BeginChild("##RenderChild", ImVec2(235, 230), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    {
        if (ImGui::Checkbox("Vision 360", &ESPRadar::bVision360)) {
            // Now handled in hook_opengl.cpp (ApplyVision360)
        }
        if (ImGui::Checkbox("Full Bright", &ESPRadar::bFullBright)) {
            // Now handled in hook_opengl.cpp (ApplyFullBright)
        }
        if (ImGui::Checkbox("Max Zoom", &ESPRadar::bMaxZoom)) {
            // Now handled in hook_opengl.cpp (ApplyMaxZoom)
        }
        if (ESPRadar::bMaxZoom)
            ImGui::SliderFloat("Max Zoom Limit", &ESPRadar::fMaxZoomLimit, 2.5f, 4.0f, "%.2fx");

        ImGui::Spacing( );
        ImGui::Separator( );
        ImGui::Text("Visuals & Radar");
        if (ESPRadar::g_DevMode) {
            ImGui::Checkbox("Enable HUD Overlay", &ESPRadar::bEnableHUDOverlay);
            ImGui::Checkbox("Show Local Coords", &ESPRadar::bShowLocalCoords);
            ImGui::Checkbox("Show Nearby Players", &ESPRadar::bShowNearbyPlayersList);
            ImGui::Checkbox("Show Map Players (WorldMap)", &ESPRadar::bShowMapPlayersList);
            ImGui::Checkbox("Show Map Players ALL (sin faccion)", &ESPRadar::bShowMapPlayersAll);
            ImGui::Checkbox("Show All On Map (mapa M)", &ESPRadar::bShowAllOnMap);
            ImGui::Checkbox("Refresco Radio (~3s)", &ESPRadar::bRefreshViaRadio);
            if (ESPRadar::bShowMapPlayersAll || ESPRadar::bShowAllOnMap)
                ImGui::SliderFloat("Cache TTL (s)", &ESPRadar::fMapPlayersCacheTTL, 30.0f, 900.0f, "%.0fs");
            ImGui::Checkbox("Show Nearby Zombies", &ESPRadar::bShowNearbyZombiesList);
            ImGui::Checkbox("Show JNI Debug", &ESPRadar::bShowJNIDebug);
        }
        ImGui::Checkbox("Enable 2D Radar", &ESPRadar::bEnableRadar);
        ImGui::Checkbox("Zombie ESP", &ESPRadar::bEnableZombieESP);
        ImGui::Checkbox("Player ESP", &ESPRadar::bEnablePlayerESP);
        ImGui::Checkbox("Glow Jugadores", &ESPRadar::bPlayerGlow);
        if (ESPRadar::bPlayerGlow)
            ImGui::SliderFloat("Glow Alpha", &ESPRadar::fPlayerGlowAlpha, 0.05f, 1.0f, "%.2f");
        ImGui::Checkbox("ESP Boxes", &ESPRadar::bESPShowBoxes);
        ImGui::Checkbox("ESP Distance", &ESPRadar::bESPShowDistance);
        ImGui::Checkbox("ESP Health", &ESPRadar::bESPShowHealth);
        ImGui::SliderFloat("Max Dist", &ESPRadar::fESPMaxDistance, 10.0f, 150.0f, "%.0fm");
        ImGui::SliderFloat("Zombie Max HP", &ESPRadar::fZombieMaxHealth, 1.0f, 10.0f, "%.1f");
        ImGui::SliderFloat("Radar Zoom", &ESPRadar::fRadarScale, 1.0f, 8.0f, "%.1fx");
        ImGui::SliderFloat("Radar Opacity", &ESPRadar::fRadarOpacity, 0.05f, 1.0f, "%.2f");
        ImGui::Checkbox("Radar Isometrico", &ESPRadar::bRadarIsometric);
        ImGui::Checkbox("Aim Circle", &ESPRadar::bAimCircle);
        if (ESPRadar::bAimCircle)
            ImGui::SliderFloat("Reticle Radius (tiles)", &ESPRadar::fAimCircleRadius, 0.5f, 4.0f, "%.1f");
    }
    ImGui::EndChild( );
}