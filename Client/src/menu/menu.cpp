#include "menu.hpp"
#include "../hooks/hooks.hpp"
#include "../dependencies/imgui/imgui.h"
#include "../dependencies/imgui/imgui_impl_win32.h"
#include "../gui/byte.h"
#include "../gui/fonts.hpp"
#include "../gui/gui.hpp"
#include "../sdk/kryptopz_sdk.hpp"

#include "../sdk/esp_radar.hpp"

namespace ig = ImGui;

namespace Menu {
    void InitializeContext(HWND hwnd) {
        if (ig::GetCurrentContext( ))
            return;

        ig::CreateContext( );
        ImGui_ImplWin32_Init(hwnd);

        ImGuiIO& io = ig::GetIO( );
        io.IniFilename = io.LogFilename = "kryptopz_log";//nullptr;

        ImGui::StyleColorsDark();

        io.ConfigFlags = ImGuiConfigFlags_NoMouseCursorChange;

        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = 5.3f;
        style.FrameRounding = 2.3f;
        style.ScrollbarRounding = 0;

        style.Colors[ImGuiCol_Button] = ImVec4(1.0f, 0.0f, 0.0f, 0.9f);
        style.Colors[ImGuiCol_ButtonHovered] = ImVec4(1.0f, 0.0f, 0.0f, 0.7f);
        style.Colors[ImGuiCol_ButtonActive] = ImVec4(1.0f, 0.0f, 0.0f, 0.5f);
        style.Colors[ImGuiCol_FrameBg] = ImVec4(1.0f, 0.0f, 0.0f, 0.3f);

        // Load Fonts
        ImFontConfig font_config;
        font_config.PixelSnapH = false;
        font_config.OversampleH = 5;
        font_config.OversampleV = 5;
        font_config.RasterizerMultiply = 1.2f;
        font_config.FontDataOwnedByAtlas = false;
        
        static const ImWchar ranges[] = {
            0x0020, 0x00FF, // Basic Latin + Latin Supplement
            0x0400, 0x052F, // Cyrillic + Cyrillic Supplement
            0x2DE0, 0x2DFF, // Cyrillic Extended-A
            0xA640, 0xA69F, // Cyrillic Extended-B
            0xE000, 0xE226, // icons
            0,
        };

        Fonts::medium = io.Fonts->AddFontFromMemoryTTF(InterMedium, sizeof(InterMedium), 15.0f, &font_config, ranges);
        Fonts::semibold = io.Fonts->AddFontFromMemoryTTF(InterSemiBold, sizeof(InterSemiBold), 17.0f, &font_config, ranges);
        io.Fonts->Build();
    }
    
    void Render( ) {
        // Update ESP & Radar entity data
        ESPRadar::Update();

        // Render Screen ESP Overlay
        ESPRadar::RenderESP();

        // Render On-Screen Compass (N/E/S/O anchored to the world)
        ESPRadar::RenderScreenCompass();

        // Render 2D Minimap Radar
        ESPRadar::RenderRadar();

        // Render HUD Overlay (Local Coords & Nearby Players)
        ESPRadar::RenderOverlay();

        // Render Floating Nearby Items Window
        ESPRadar::RenderItemsWindow();

        if (!bShowMenu) {
            return;
        }

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ig::SetNextWindowSize({ 570, 340 });
        ImVec2 center = ig::GetMainViewport()->GetCenter();
        ig::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ig::SetNextWindowBgAlpha(0.95f);
        
        GUI::RenderMain();
        
        ImGui::PopStyleVar();
    }
} // namespace Menu

