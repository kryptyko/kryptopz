#include "../../../console/console.hpp"

#include <iostream>
#define ENABLE_BACKEND_OPENGL

#ifdef ENABLE_BACKEND_OPENGL
#include <Windows.h>

#include <memory>

#include "hook_opengl.hpp"

#include "../../../dependencies/imgui/imgui_impl_opengl3.h"
#include "../../../dependencies/imgui/imgui_impl_win32.h"
#include "../../../dependencies/minhook/MinHook.h"

#include "../../hooks.hpp"
#include "../../../gui/fonts.hpp"

#include "../../../sdk/globals.hpp"
#include "../../../sdk/esp_radar.hpp"

#include "../../../menu/menu.hpp"

static std::add_pointer_t<BOOL WINAPI(HDC)> oWglSwapBuffers;
static BOOL WINAPI hkWglSwapBuffers(HDC Hdc) {
    if (!H::bShuttingDown && ImGui::GetCurrentContext( )) {
        if (!ImGui::GetIO( ).BackendRendererUserData)
            ImGui_ImplOpenGL3_Init( );

        ImGui_ImplOpenGL3_NewFrame( );
        ImGui_ImplWin32_NewFrame( );
        ImGui::NewFrame( );
        
        Menu::Render( );
        ImGui::Render( );
        
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData( ));
    }

    // Vision 360: mantener forzado cada frame desde el hilo principal Java (render).
    // ApplyVision360() hace early-exit si esta apagado y nunca estuvo encendido, y
    // restaura el campo real en la transicion OFF.
        if (!H::bShuttingDown && pJVM != nullptr) {
            JNIEnv* env = nullptr;
            if (pJVM->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_8) == JNI_OK) {
                ESPRadar::ApplyVision360(env);
                ESPRadar::ApplyAlwaysHit(env);
                ESPRadar::ApplyMaxZoom(env);
                ESPRadar::ApplyZombiesDontAttack(env);
                ESPRadar::ApplyVehicleAlwaysRun(env);
                ESPRadar::ApplyUnlimitedAmmo(env);
                ESPRadar::ApplyNoRecoil(env);
                ESPRadar::ApplySilencerMP(env);
                ESPRadar::ApplyItemRepair(env);
                ESPRadar::ApplyRemotePlayerGlow(env);
                ESPRadar::ApplyAlwaysDay(env);
                ESPRadar::ApplyNoBadMoodles(env);
                ESPRadar::ApplyFullBright(env);
                ESPRadar::ApplyWorldMapAllPlayers(env);
                ESPRadar::ApplyWorldMapLayers(env);
                ESPRadar::ApplyWorldMapTeleport(env);
                ESPRadar::ApplyAimCircle(env);
            } else if (pJVM->AttachCurrentThread(reinterpret_cast<void**>(&env), nullptr) == JNI_OK) {
                ESPRadar::ApplyVision360(env);
                ESPRadar::ApplyAlwaysHit(env);
                ESPRadar::ApplyMaxZoom(env);
                ESPRadar::ApplyZombiesDontAttack(env);
                ESPRadar::ApplyVehicleAlwaysRun(env);
                ESPRadar::ApplyUnlimitedAmmo(env);
                ESPRadar::ApplyNoRecoil(env);
                ESPRadar::ApplySilencerMP(env);
                ESPRadar::ApplyItemRepair(env);
                ESPRadar::ApplyRemotePlayerGlow(env);
                ESPRadar::ApplyAlwaysDay(env);
                ESPRadar::ApplyNoBadMoodles(env);
                ESPRadar::ApplyFullBright(env);
                ESPRadar::ApplyWorldMapAllPlayers(env);
                ESPRadar::ApplyWorldMapLayers(env);
                ESPRadar::ApplyWorldMapTeleport(env);
                ESPRadar::ApplyAimCircle(env);
            }
        }

    return oWglSwapBuffers(Hdc);
}

namespace GL {
    void Hook(HWND hwnd) {
        HMODULE openGL32 = GetModuleHandleA("opengl32.dll");
        if (openGL32) {
            LOG("[+] OpenGL32: ImageBase: 0x%p\n", openGL32);

            void* fnWglSwapBuffers = reinterpret_cast<void*>(GetProcAddress(openGL32, "wglSwapBuffers"));
            if (fnWglSwapBuffers) {
                Menu::InitializeContext(hwnd);

                // Hook
                LOG("[+] OpenGL32: fnWglSwapBuffers: 0x%p\n", fnWglSwapBuffers);

                static MH_STATUS wsbStatus = MH_CreateHook(reinterpret_cast<void**>(fnWglSwapBuffers), &hkWglSwapBuffers, reinterpret_cast<void**>(&oWglSwapBuffers));

                MH_EnableHook(fnWglSwapBuffers);
            }
        }
    }

    void Unhook( ) {
        if (ImGui::GetCurrentContext( )) {
            
            if (ImGui::GetIO( ).BackendRendererUserData)
                ImGui_ImplOpenGL3_Shutdown( );

            if (ImGui::GetIO( ).BackendPlatformUserData)
                ImGui_ImplWin32_Shutdown( );

            ImGui::DestroyContext( );
        }
    }
} // namespace GL
#else
#include <Windows.h>
namespace GL {
    void Hook(HWND hwnd) { LOG("[!] OpenGL backend is not enabled!\n"); }
    void Unhook( ) { }
} // namespace GL
#endif
