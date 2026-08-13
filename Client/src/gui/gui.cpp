#include "gui.hpp"

#include "../../src/sdk/kryptopz_sdk.hpp"
#include "../../src/sdk/version.hpp"
#include "../../src/sdk/esp_radar.hpp"
#include "windows/gui_includes.hpp"

#include "windows/about.hpp"
#include "windows/items.hpp"
#include "windows/player.hpp"
#include "windows/render.hpp"

// #include "windows/online.hpp"
#include "windows/config.hpp"
// #include "windows/debug.hpp"
// #include "windows/debug/gamelogs.hpp"
// #include "windows/debug/terminal.hpp"
// #include "windows/debug/testing.hpp"

namespace GUI {
    enum heads {
        Player,
        Render,
        Items,
        Online,
        AvailableMods,
        Config,
        About,
    };

    void RenderMain( ) {
        ImGui::SetNextWindowSize({570, 340});
        ImGui::SetNextWindowBgAlpha(0.95f);

        static heads head_selected = Player;

        ImGui::SetNextWindowSize({570, 340});
        ImGui::SetNextWindowBgAlpha(0.95f);
        ImGui::Begin("Kryptopz", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar);
        {
            auto draw = ImGui::GetWindowDrawList( );
            auto pos = ImGui::GetWindowPos( );
            auto size = ImGui::GetWindowSize( );

            draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + 51), ImColor(24, 24, 24), 9.0f, ImDrawFlags_RoundCornersTop);
            draw->AddRectFilledMultiColorRounded(pos, ImVec2(pos.x + 55, pos.y + 51), ImColor(1.0f, 1.0f, 1.0f, 0.00f), ImColor(1.0f, 1.0f, 1.0f, 0.05f), ImColor(1.0f, 1.0f, 1.0f, 0.00f), ImColor(1.0f, 1.0f, 1.0f, 0.00f), ImColor(1.0f, 1.0f, 1.0f, 0.05f), 9.0f, ImDrawFlags_RoundCornersTopLeft);

            draw->AddText(Fonts::semibold, 18.0f, ImVec2(pos.x + 25, pos.y + 13), ImColor(209, 41, 36), "Kryptopz");
            draw->AddText(Fonts::semibold, 13.0f, ImVec2(pos.x + 25, pos.y + 28), ImColor(161, 40, 40), "v" KRYPTOPZ_VERSION_STRING);

            ImGui::SetCursorPos({125, 19});
            if (elements::tab("Player", head_selected == heads::Player))
                head_selected = heads::Player;
            ImGui::SameLine( );
            if (elements::tab("Render", head_selected == heads::Render))
                head_selected = heads::Render;
            ImGui::SameLine( );
            if (elements::tab("Items", head_selected == heads::Items))
                head_selected = heads::Items;
            ImGui::SameLine( );
            if (elements::tab("Online", head_selected == heads::Online))
                head_selected = heads::Online;
            /*ImGui::SameLine();
            if (elements::tab("Mods", head_selected == heads::AvailableMods)) head_selected = heads::AvailableMods;*/
            ImGui::SameLine( );
            if (elements::tab("Config", head_selected == heads::Config))
                head_selected = heads::Config;
            ImGui::SameLine( );
            ImGui::SetCursorPos({size.x - 60, ImGui::GetCursorPosY( )});
            if (elements::tab("About", head_selected == heads::About))
                head_selected = heads::About;

            switch (head_selected) {
                case heads::Player:
                    RenderPlayer( );
                    break;
                case heads::Render:
                    RenderRender( );
                    break;
                case heads::Items:
                    RenderItems( );
                    break;
                /*case heads::Online:
                    //RenderOnline();
                    break;*/
                case heads::AvailableMods:
                    break;
                case heads::Config:
                    // RenderConfig();
                    break;
                case heads::About:
                    RenderAbout( );
                    break;
                default:
                    break;
            }
        }
        ImGui::End( );
    }
} // namespace GUI
