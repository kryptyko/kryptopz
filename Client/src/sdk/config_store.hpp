#pragma once

#include <Windows.h>
#include <string>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "esp_radar.hpp"

// Persistencia de la configuracion de Kryptopz en un archivo key=value
// junto al DLL (mismo patron que la licencia). Se carga al inyectar y se
// guarda al descargar la DLL.
namespace KryptopzConfig {

    inline std::string GetConfigPath() {
        HMODULE mod = nullptr;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCSTR>(&GetConfigPath), &mod) == 0) {
            return "";
        }
        char path[MAX_PATH] = {0};
        DWORD len = GetModuleFileNameA(mod, path, MAX_PATH);
        if (len == 0)
            return "";
        std::string p(path);
        size_t slash = p.find_last_of("\\/");
        if (slash == std::string::npos)
            return "";
        return p.substr(0, slash + 1) + "kryptopz_config.cfg";
    }

    inline std::string Trim(const std::string& s) {
        size_t start = s.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) return "";
        size_t end = s.find_last_not_of(" \t\r\n");
        return s.substr(start, end - start + 1);
    }

    inline void ApplyKey(const std::string& key, const std::string& value) {
        using namespace ESPRadar;
        bool bv = value == "1" || value == "true" || value == "TRUE";

        if (key == "bEnableItems") bEnableItems = bv;
        else if (key == "bShowItemsWindow") bShowItemsWindow = bv;
        else if (key == "bItemsWindowExpanded") bItemsWindowExpanded = bv;
        else if (key.rfind("ItemWhitelist_", 0) == 0) {
            std::string cat = key.substr(std::string("ItemWhitelist_").size());
            std::vector<std::string> pats;
            std::stringstream ss(value);
            std::string item;
            while (std::getline(ss, item, ';')) {
                if (!item.empty())
                    pats.push_back(item);
            }
            g_CategoryWhitelist[cat] = std::move(pats);
        }
        else if (key == "bFilterMelee") bFilterMelee = bv;
        else if (key == "bFilterFirearms") bFilterFirearms = bv;
        else if (key == "bFilterAmmo") bFilterAmmo = bv;
        else if (key == "bFilterFood") bFilterFood = bv;
        else if (key == "bFilterMedical") bFilterMedical = bv;
        else if (key == "bFilterLiterature") bFilterLiterature = bv;
        else if (key == "bFilterClothing") bFilterClothing = bv;
        else if (key == "bFilterOther") bFilterOther = bv;

        else if (key == "bUnlimitedCarry") bUnlimitedCarry = bv;
        else if (key == "bGodMode") bGodMode = bv;
        else if (key == "bHealthCheat") bHealthCheat = bv;
        else if (key == "bAlwaysHeadshot") bAlwaysHeadshot = bv;
        else if (key == "bVision360") bVision360 = bv;
        else if (key == "bAlwaysDay") bAlwaysDay = bv;
        else if (key == "bAlwaysHit") bAlwaysHit = bv;
        else if (key == "bFullBright") bFullBright = bv;
        else if (key == "bMaxZoom") bMaxZoom = bv;
        else if (key == "fMaxZoomLimit") fMaxZoomLimit = std::stof(value);
        else if (key == "bZombiesDontAttack") bZombiesDontAttack = bv;
        else if (key == "bVehicleAlwaysRun") bVehicleAlwaysRun = bv;
        else if (key == "bUnlimitedAmmo") bUnlimitedAmmo = bv;
        else if (key == "bPlayerGlow") bPlayerGlow = bv;
        else if (key == "fPlayerGlowAlpha") fPlayerGlowAlpha = std::stof(value);

        else if (key == "bNoBadMoodlesPanic") bNoBadMoodlesPanic = bv;
        else if (key == "bNoBadMoodlesStress") bNoBadMoodlesStress = bv;
        else if (key == "bNoBadMoodlesBoredom") bNoBadMoodlesBoredom = bv;
        else if (key == "bNoBadMoodlesUnhappiness") bNoBadMoodlesUnhappiness = bv;
        else if (key == "bNoBadMoodlesDrunk") bNoBadMoodlesDrunk = bv;
        else if (key == "bNoBadMoodlesDiscomfort") bNoBadMoodlesDiscomfort = bv;
        else if (key == "bNoBadMoodlesTired") bNoBadMoodlesTired = bv;
        else if (key == "bNoBadMoodlesHungry") bNoBadMoodlesHungry = bv;
        else if (key == "bNoBadMoodlesThirsty") bNoBadMoodlesThirsty = bv;
        else if (key == "bNoBadMoodlesPain") bNoBadMoodlesPain = bv;
        else if (key == "bNoBadMoodlesWet") bNoBadMoodlesWet = bv;
        else if (key == "bNoBadMoodlesSick") bNoBadMoodlesSick = bv;

        else if (key == "bOptimalCalories") bOptimalCalories = bv;
        else if (key == "fOptimalCalories") fOptimalCalories = std::stof(value);
        else if (key == "bOptimalWeight") bOptimalWeight = bv;
        else if (key == "fOptimalWeight") fOptimalWeight = std::stof(value);

        else if (key == "bNoRecoil") bNoRecoil = bv;
        else if (key == "bUnlimitedCondition") bUnlimitedCondition = bv;
        else if (key == "bAutoRepairItems") bAutoRepairItems = bv;

        else if (key == "bTeleportArm") bTeleportArm = bv;
        else if (key == "fTeleportSpeed") fTeleportSpeed = std::stof(value);
        else if (key == "bAimCircle") bAimCircle = bv;
        else if (key == "fAimCircleRadius") fAimCircleRadius = std::stof(value);

        else if (key == "bEnableRadar") bEnableRadar = bv;
        else if (key == "bRadarMinimized") bRadarMinimized = bv;
        else if (key == "bEnableZombieESP") bEnableZombieESP = bv;
        else if (key == "bEnablePlayerESP") bEnablePlayerESP = bv;
        else if (key == "bESPShowBoxes") bESPShowBoxes = bv;
        else if (key == "bESPShowDistance") bESPShowDistance = bv;
        else if (key == "bESPShowHealth") bESPShowHealth = bv;

        else if (key == "fRadarScale") fRadarScale = std::stof(value);
        else if (key == "fRadarOpacity") fRadarOpacity = std::stof(value);
        else if (key == "fESPMaxDistance") fESPMaxDistance = std::stof(value);
        else if (key == "fESPScreenScale") fESPScreenScale = std::stof(value);
        else if (key == "fZombieMaxHealth") fZombieMaxHealth = std::stof(value);

        else if (key == "bEnableHUDOverlay") bEnableHUDOverlay = bv;
        else if (key == "bShowLocalCoords") bShowLocalCoords = bv;
        else if (key == "bShowNearbyPlayersList") bShowNearbyPlayersList = bv;
        else if (key == "bShowNearbyZombiesList") bShowNearbyZombiesList = bv;
        else if (key == "bShowAllPlayers") bShowAllPlayers = bv;
        // Migracion v0.3.32: los toggles viejos de jugadores en el .cfg se combinan.
        // bShowMapPlayersAll / bShowAllOnMap prendian el pipeline completo; cualquiera
        // de los dos ON migra a bShowAllPlayers. bShowMapPlayersList (HUD censurado
        // vanilla) se ignora porque el HUD ahora esta ligado al toggle unico.
        else if (key == "bShowMapPlayersAll" && bv) bShowAllPlayers = true;
        else if (key == "bShowAllOnMap" && bv) bShowAllPlayers = true;
        else if (key == "bShowMapPlayersList") { /* obsoleto: se ignora en v0.3.32 */ }
        else if (key == "bRefreshViaRadio") bRefreshViaRadio = bv;
        else if (key == "fMapPlayersCacheTTL") fMapPlayersCacheTTL = std::stof(value);
        else if (key == "bShowJNIDebug") bShowJNIDebug = bv;

        else if (key == "g_DevMode") g_DevMode = bv;
        else if (key == "bRadarIsometric") bRadarIsometric = bv;
    }

    inline void Load() {
        std::string path = GetConfigPath();
        if (path.empty())
            return;

        std::ifstream file(path);
        if (!file.is_open())
            return;

        std::string line;
        while (std::getline(file, line)) {
            std::string trimmed = Trim(line);
            if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == '[')
                continue;

            size_t eq = trimmed.find('=');
            if (eq == std::string::npos)
                continue;

            std::string key = Trim(trimmed.substr(0, eq));
            std::string value = Trim(trimmed.substr(eq + 1));
            if (key.empty())
                continue;

            try {
                ApplyKey(key, value);
            } catch (...) {
                // clave con valor invalido: ignorar y seguir con el resto
            }
        }
    }

    inline void Save() {
        std::string path = GetConfigPath();
        if (path.empty())
            return;

        using namespace ESPRadar;
        std::ofstream file(path, std::ios::out | std::ios::trunc);
        if (!file.is_open())
            return;

        file << "# Kryptopz configuration (auto-generated)\n\n";
        file << "[Cheats]\n";
        file << "bEnableItems=" << (bEnableItems ? "1" : "0") << "\n";
        file << "bShowItemsWindow=" << (bShowItemsWindow ? "1" : "0") << "\n";
        file << "bItemsWindowExpanded=" << (bItemsWindowExpanded ? "1" : "0") << "\n";
        for (const auto& kv : g_CategoryWhitelist) {
            file << "ItemWhitelist_" << kv.first << "=";
            for (size_t i = 0; i < kv.second.size(); i++) {
                if (i > 0)
                    file << ";";
                file << kv.second[i];
            }
            file << "\n";
        }
        file << "bFilterMelee=" << (bFilterMelee ? "1" : "0") << "\n";
        file << "bFilterFirearms=" << (bFilterFirearms ? "1" : "0") << "\n";
        file << "bFilterAmmo=" << (bFilterAmmo ? "1" : "0") << "\n";
        file << "bFilterFood=" << (bFilterFood ? "1" : "0") << "\n";
        file << "bFilterMedical=" << (bFilterMedical ? "1" : "0") << "\n";
        file << "bFilterLiterature=" << (bFilterLiterature ? "1" : "0") << "\n";
        file << "bFilterClothing=" << (bFilterClothing ? "1" : "0") << "\n";
        file << "bFilterOther=" << (bFilterOther ? "1" : "0") << "\n";
        file << "bUnlimitedCarry=" << (bUnlimitedCarry ? "1" : "0") << "\n";
        file << "bGodMode=" << (bGodMode ? "1" : "0") << "\n";
        file << "bHealthCheat=" << (bHealthCheat ? "1" : "0") << "\n";
        file << "bAlwaysHeadshot=" << (bAlwaysHeadshot ? "1" : "0") << "\n";
        file << "bVision360=" << (bVision360 ? "1" : "0") << "\n";
        file << "bAlwaysDay=" << (bAlwaysDay ? "1" : "0") << "\n";
        file << "bAlwaysHit=" << (bAlwaysHit ? "1" : "0") << "\n";
        file << "bFullBright=" << (bFullBright ? "1" : "0") << "\n";
        file << "bMaxZoom=" << (bMaxZoom ? "1" : "0") << "\n";
        file << "fMaxZoomLimit=" << fMaxZoomLimit << "\n";
        file << "bZombiesDontAttack=" << (bZombiesDontAttack ? "1" : "0") << "\n";
        file << "bVehicleAlwaysRun=" << (bVehicleAlwaysRun ? "1" : "0") << "\n";
         file << "bUnlimitedAmmo=" << (bUnlimitedAmmo ? "1" : "0") << "\n";
         file << "bPlayerGlow=" << (bPlayerGlow ? "1" : "0") << "\n";
         file << "fPlayerGlowAlpha=" << fPlayerGlowAlpha << "\n";

        file << "bNoBadMoodlesPanic=" << (bNoBadMoodlesPanic ? "1" : "0") << "\n";
        file << "bNoBadMoodlesStress=" << (bNoBadMoodlesStress ? "1" : "0") << "\n";
        file << "bNoBadMoodlesBoredom=" << (bNoBadMoodlesBoredom ? "1" : "0") << "\n";
        file << "bNoBadMoodlesUnhappiness=" << (bNoBadMoodlesUnhappiness ? "1" : "0") << "\n";
        file << "bNoBadMoodlesDrunk=" << (bNoBadMoodlesDrunk ? "1" : "0") << "\n";
        file << "bNoBadMoodlesDiscomfort=" << (bNoBadMoodlesDiscomfort ? "1" : "0") << "\n";
        file << "bNoBadMoodlesTired=" << (bNoBadMoodlesTired ? "1" : "0") << "\n";
        file << "bNoBadMoodlesHungry=" << (bNoBadMoodlesHungry ? "1" : "0") << "\n";
        file << "bNoBadMoodlesThirsty=" << (bNoBadMoodlesThirsty ? "1" : "0") << "\n";
        file << "bNoBadMoodlesPain=" << (bNoBadMoodlesPain ? "1" : "0") << "\n";
        file << "bNoBadMoodlesWet=" << (bNoBadMoodlesWet ? "1" : "0") << "\n";
        file << "bNoBadMoodlesSick=" << (bNoBadMoodlesSick ? "1" : "0") << "\n";

        file << "bOptimalCalories=" << (bOptimalCalories ? "1" : "0") << "\n";
        file << "fOptimalCalories=" << fOptimalCalories << "\n";
        file << "bOptimalWeight=" << (bOptimalWeight ? "1" : "0") << "\n";
        file << "fOptimalWeight=" << fOptimalWeight << "\n";

        file << "bNoRecoil=" << (bNoRecoil ? "1" : "0") << "\n";
        file << "bUnlimitedCondition=" << (bUnlimitedCondition ? "1" : "0") << "\n";
        file << "bAutoRepairItems=" << (bAutoRepairItems ? "1" : "0") << "\n";

        file << "bTeleportArm=" << (bTeleportArm ? "1" : "0") << "\n";
        file << "fTeleportSpeed=" << fTeleportSpeed << "\n";
        file << "bAimCircle=" << (bAimCircle ? "1" : "0") << "\n";
        file << "fAimCircleRadius=" << fAimCircleRadius << "\n";

        file << "\n[Visuals]\n";
        file << "bEnableRadar=" << (bEnableRadar ? "1" : "0") << "\n";
        file << "bRadarMinimized=" << (bRadarMinimized ? "1" : "0") << "\n";
        file << "bEnableZombieESP=" << (bEnableZombieESP ? "1" : "0") << "\n";
        file << "bEnablePlayerESP=" << (bEnablePlayerESP ? "1" : "0") << "\n";
        file << "bESPShowBoxes=" << (bESPShowBoxes ? "1" : "0") << "\n";
        file << "bESPShowDistance=" << (bESPShowDistance ? "1" : "0") << "\n";
        file << "bESPShowHealth=" << (bESPShowHealth ? "1" : "0") << "\n";
        file << "fRadarScale=" << fRadarScale << "\n";
        file << "fRadarOpacity=" << fRadarOpacity << "\n";
        file << "fESPMaxDistance=" << fESPMaxDistance << "\n";
        file << "fESPScreenScale=" << fESPScreenScale << "\n";
        file << "fZombieMaxHealth=" << fZombieMaxHealth << "\n";
        file << "bRadarIsometric=" << (bRadarIsometric ? "1" : "0") << "\n";

        file << "\n[HUD]\n";
        file << "bEnableHUDOverlay=" << (bEnableHUDOverlay ? "1" : "0") << "\n";
        file << "bShowLocalCoords=" << (bShowLocalCoords ? "1" : "0") << "\n";
        file << "bShowNearbyPlayersList=" << (bShowNearbyPlayersList ? "1" : "0") << "\n";
        file << "bShowNearbyZombiesList=" << (bShowNearbyZombiesList ? "1" : "0") << "\n";
        file << "bShowAllPlayers=" << (bShowAllPlayers ? "1" : "0") << "\n";
        file << "bRefreshViaRadio=" << (bRefreshViaRadio ? "1" : "0") << "\n";
        file << "fMapPlayersCacheTTL=" << fMapPlayersCacheTTL << "\n";
        file << "bShowJNIDebug=" << (bShowJNIDebug ? "1" : "0") << "\n";

        file << "\n[Developer]\n";
        file << "g_DevMode=" << (g_DevMode ? "1" : "0") << "\n";
    }

} // namespace KryptopzConfig
