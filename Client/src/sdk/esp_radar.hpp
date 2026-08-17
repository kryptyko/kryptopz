#pragma once

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <jni.h>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct TargetEntity {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float health = 1.0f;
    int javaId = 0;              // IsoMovingObject.getID() (para inyectar en ballisticsSpreadData)
    bool isZombie = false;
    bool isPlayer = false;
    bool isDead = false;
    bool isItem = false;
    float distance = 0.0f;
    std::string name;
    std::string fullType;           // module.type (ej: Base.CarpentryBook1)
    std::string equippedWeapon; // Empty if none
    std::string category;
};

struct PlayerPos {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    bool valid = false;
};

struct ContainerItemData {
    std::string itemName;
    std::string fullType;           // module.type (ej: Base.CarpentryBook1)
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float distance = 0.0f;
    std::string category;
};

struct WorldMapPlayerData {
    std::string name;
    float x = 0.0f;
    float y = 0.0f;
    short onlineID = 0;
    bool invisible = false;
    bool disguised = false;
};

// Cache persistente de ultima posicion conocida de los jugadores conectados.
// El juego purga WorldMapRemotePlayers/IDToPlayerMap a los 5s para los que no
// reciben sync (relevancia MP), asi que guardamos aqui la ultima posicion y la
// re-inyectamos en el mapa M hasta que expire el TTL (fMapPlayersCacheTTL).
struct MapPlayerCacheEntry {
    std::string name;
    float x = 0.0f;
    float y = 0.0f;
    short onlineID = 0;
    bool invisible = false;
    bool disguised = false;
    std::chrono::steady_clock::time_point lastSeen;
};

struct JNIDebugStatus {
    bool jvmHooked = false;
    bool jniAttached = false;
    bool playerInstanceValid = false;
    bool currentCellValid = false;
    uintptr_t jvmAddr = 0;
    uintptr_t jniAddr = 0;
    int zombieCount = 0;
    int playerCount = 0;
    int objectListSize = 0;
    int zombieListSize = 0;
    bool criticalHitActive = false;
    bool criticalHitCheatOn = false;
    bool alwaysHitActive = false;
    bool fullBrightActive = false;
    std::string lastException;

    // Telemetria anti-fuga de refs (v0.3.13): memoria privada del proceso (nativo,
    // incluye la tabla de local refs del hilo) + heap del JVM. Se muestran en el
    // HUD de debug para detectar crecimiento progresivo (fuga) en vivo.
    size_t procPrivateBytes = 0;
    size_t procPrivateBytesPeak = 0;
    size_t jvmHeapUsed = 0;
    size_t jvmHeapTotal = 0;
};

namespace ESPRadar {
    // Global Config Settings
    inline bool bEnableRadar = true;
    inline bool bRadarMinimized = false;
    inline bool bEnableZombieESP = true;
    inline bool bEnablePlayerESP = true;
    inline bool bEnableItems = false;
    inline bool bShowItemsWindow = false;
    inline bool bItemsWindowExpanded = false;
    inline bool bESPShowBoxes = true;

    // Whitelist de items POR CATEGORIA: mapa categoria canonica -> lista de patrones
    // (case-insensitive) que matchean contra fullType (Base.CarpentryBook1) o el nombre.
    // Categoria sin entrada o lista vacia = mostrar todo de esa categoria.
    inline std::unordered_map<std::string, std::vector<std::string>> g_CategoryWhitelist;

    // Normaliza la categoria del juego a una de las 8 canonicas del menu.
    inline std::string NormalizeCategory(const std::string& cat) {
        if (cat == "Melee") return "Melee";
        if (cat == "Firearm") return "Firearm";
        if (cat == "Ammo") return "Ammo";
        if (cat == "Food") return "Food";
        if (cat == "FirstAid") return "FirstAid";
        if (cat == "Literature") return "Literature";
        if (cat == "Clothing") return "Clothing";
        return "Other";
    }

    inline bool IsItemWhitelisted(const std::string& category, const std::string& fullType, const std::string& name) {
        if (category.empty( ))
            return true;
        auto it = g_CategoryWhitelist.find(NormalizeCategory(category));
        if (it == g_CategoryWhitelist.end( ) || it->second.empty( ))
            return true;
        std::string hay = fullType + " " + name;
        std::transform(hay.begin( ), hay.end( ), hay.begin( ), [](unsigned char c) { return (char)std::tolower(c); });
        for (const auto& pat : it->second) {
            if (pat.empty( ))
                continue;
            std::string p = pat;
            std::transform(p.begin( ), p.end( ), p.begin( ), [](unsigned char c) { return (char)std::tolower(c); });
            if (hay.find(p) != std::string::npos)
                return true;
        }
        return false;
    }

    // Player Hacks
    inline bool bUnlimitedCarry = false;
    inline bool bGodMode = false;
    inline bool bHealthCheat = false;
    inline bool bAlwaysHeadshot = false;
    inline bool bVision360 = false;
    inline bool bAlwaysDay = false;
    inline bool bAlwaysHit = false;
    inline bool bFullBright = false;
    inline bool bMaxZoom = false;
    inline float fMaxZoomLimit = 3.0f;
    inline bool bZombiesDontAttack = false;
     inline bool bVehicleAlwaysRun = false;
     inline bool bUnlimitedAmmo = false;

     // Glow through walls de jugadores remotos (outline nativo del juego).
     // Usa IsoObject.setOutlineHighlight + setOutlineHighlightCol, pintando la
     // silueta del personaje en un FBO separado (depthMask=false) y compondiendola
     // sobre la escena => visible a traves de paredes. Indetectable en MP (solo render).
     inline bool bPlayerGlow = false;
     inline float fPlayerGlowAlpha = 0.55f; // 0.05 .. 1.0


    // No Bad Moodles (opcion C): un toggle individual por stat que alimenta los
    // moodles malos. Se fuerzan a 0 (minimo) en el hilo de Update() para que el
    // moodle no aparezca. Los stats los calcula el cliente (indetectable).
    inline bool bNoBadMoodlesPanic = false;        // PANIC (0-100)
    inline bool bNoBadMoodlesStress = false;       // STRESS + NICOTINE_WITHDRAWAL (0-1)
    inline bool bNoBadMoodlesBoredom = false;      // BOREDOM (0-100)
    inline bool bNoBadMoodlesUnhappiness = false;  // UNHAPPINESS (0-100)
    inline bool bNoBadMoodlesDrunk = false;        // INTOXICATION (0-100)
    inline bool bNoBadMoodlesDiscomfort = false;   // DISCOMFORT (0-100)
    inline bool bNoBadMoodlesTired = false;        // FATIGUE (0-1)
    inline bool bNoBadMoodlesHungry = false;       // HUNGER (0-1)
    inline bool bNoBadMoodlesThirsty = false;      // THIRST (0-1)
    inline bool bNoBadMoodlesPain = false;         // PAIN (0-100)
    inline bool bNoBadMoodlesWet = false;          // WETNESS (0-100)
    inline bool bNoBadMoodlesSick = false;         // SICKNESS (0-1)

    // Optimal Calories / Weight (v0.3.21)
    inline bool bOptimalCalories = false;          // fija calorias a fOptimalCalories
    inline float fOptimalCalories = 1200.0f;       // objetivo de calorias
    inline bool bOptimalWeight = false;            // fija peso a fOptimalWeight
    inline float fOptimalWeight = 80.0f;           // objetivo de peso (kg)

    // No Recoil (v0.3.21)
    inline bool bNoRecoil = false;                 // sin retroceso + punteria maxima + siempre derriba

    // Silencer MP (v0.3.29): silencia para los demas jugadores el sonido de tu
    // arma de fuego en MP. Mecanismo: bombea isLimitExceeded() de
    // RangedWeaponSound / LoopedRangedWeaponSound / PlayerEmptyShot sobre
    // GameClient.connection hasta superar maxPacketsPerSecond => PacketType.send
    // cancela el envio (cancelPacket) y el server nunca relayea tu disparo.
    // Tu propio tiro sigue sonando (emitter local). Indetectable: solo infla un
    // contador anti-flood cliente; sin paquetes forjados ni Core.debug.
    inline bool bSilencerMP = false;

    // Unlimited Condition + AutoRepair (v0.3.21, Fase 4)
    inline bool bUnlimitedCondition = false;       // items nunca bajan de condicion maxima
    inline bool bAutoRepairItems = false;          // items rotos/sucios/sangrados se reparan solos

    // Safe Teleport (v0.3.22, Fase 5): teletransporte smooth al clic en el mapa M.
    // El jugador se mueve gradualmente (~fTeleportSpeed tiles/s) hacia la celda
    // elegida en UIWorldMap. Movimiento client-side a velocidad <= limite del
    // AntiCheatSpeed (MAX_SPEED=20) -> indetectable en MP; solo terreno transitable
    // (aborta si el tile del paso es solido / hay pared-ventana-puerta bloqueante).
    inline bool bTeleportArm = false;              // arma el teleport (clic en mapa M define destino)
    inline float fTeleportSpeed = 15.0f;           // velocidad del movimiento suave (1-19 tiles/s)
    inline bool bTeleportPending = false;          // teleport en curso (auto, no persistido)
    inline float fTeleportTargetX = 0.0f;          // destino X (celda mundo, auto)
    inline float fTeleportTargetY = 0.0f;          // destino Y (celda mundo, auto)

    // Circulo de Mira (v0.3.23): al disparar un arma de fuego no-escopeta, los
    // zombies dentro del circulo (misma proyeccion isometrica del mundo a pantalla)
    // reciben el impacto. SP: todos los del circulo (tope 9). MP: tope 3 para no
    // activar AttackRateChecker. Mecanismo: override de CombatConfig
    // BALLISTICS_CONTROLLER_DISTANCE_THRESHOLD + inyeccion de IDs en
    // BallisticsController.ballisticsSpreadData/cached (isSpreadTarget -> isValidTarget).
    inline bool bAimCircle = false;
    inline float fAimCircleRadius = 2.0f;          // radio en tiles (0.5 .. 4.0)
    inline PlayerPos g_AimCircleCenter;            // centro del circulo (getIsoAimingPosition), auto
    inline float g_AimReticleScreenX = 0.0f;       // posicion de la reticula en pantalla (AimingReticle.getXA+screenLeft)
    inline float g_AimReticleScreenY = 0.0f;       // posicion de la reticula en pantalla (AimingReticle.getYA+screenTop)
    inline bool g_AimCircleVisible = false;        // visible solo mientras player.isAiming()

    // Item Filters
    inline bool bFilterMelee = true;
    inline bool bFilterFirearms = true;
    inline bool bFilterAmmo = true;
    inline bool bFilterFood = true;
    inline bool bFilterMedical = true;
    inline bool bFilterLiterature = true;
    inline bool bFilterClothing = true;
    inline bool bFilterOther = true;

    inline bool IsCategoryEnabled(const std::string& cat) {
        std::string c = NormalizeCategory(cat);
        if (c == "Melee")
            return bFilterMelee;
        if (c == "Firearm")
            return bFilterFirearms;
        if (c == "Ammo")
            return bFilterAmmo;
        if (c == "Food")
            return bFilterFood;
        if (c == "FirstAid")
            return bFilterMedical;
        if (c == "Literature")
            return bFilterLiterature;
        if (c == "Clothing")
            return bFilterClothing;
        return bFilterOther;
    }

    inline bool bESPShowHealth = true;
    inline bool bESPShowDistance = true;
    inline float fZombieMaxHealth = 3.8f;
    inline float fRadarScale = 3.5f;
    inline float fRadarOpacity = 0.55f;
    inline float fESPMaxDistance = 60.0f;
    inline float fZoomFactor = 1.0f;
    inline float g_CameraOffX = 0.0f;
    inline float g_CameraOffY = 0.0f;
    inline float fESPScreenScale = 1.0f;

    inline bool bEnableHUDOverlay = false;
    inline bool bShowLocalCoords = true;
    inline bool bShowNearbyPlayersList = true;
    inline bool bShowNearbyZombiesList = true;
    inline bool bShowMapPlayersList = true;
    inline bool bShowMapPlayersAll = false;
    inline bool bShowAllOnMap = false;
    inline bool bShowJNIDebug = true;

    // Cache de ultima posicion conocida (MapPlayerCacheEntry) + TTL de eviccion
    // en segundos. Los jugadores lejanos sin sync MP desaparecen de las listas del
    // juego a los 5s; este cache los conserva hasta que expire el TTL.
    inline std::unordered_map<short, MapPlayerCacheEntry> g_MapPlayerCache;
    inline float fMapPlayersCacheTTL = 30.0f;

    // Refresco de posiciones via VoiceManagerData (SyncRadioData, v0.3.20):
    // cada cliente envia al server su posicion cada ~3s (UpdateChannelsRoaming) y el
    // server la reenvia a TODOS sin filtro de faccion/relevancia. Se lee la lista
    // estatica VoiceManagerData.data (indice = onlineId) para refrescar el cache de
    // posiciones de lejanos en tiempo real. Solo lectura => indetectable en MP.
    inline bool bRefreshViaRadio = true;

    // Radar orientation & on-screen compass
    inline bool bRadarIsometric = false;

    inline bool g_DevMode = false;

    inline JNIDebugStatus g_JNIDebug;

    // Entity lists & mutex
    inline PlayerPos g_LocalPlayerPos;
    inline std::vector<TargetEntity> g_Entities;
    inline std::vector<ContainerItemData> g_ContainerItems;
    inline std::vector<WorldMapPlayerData> g_MapPlayers;
    inline std::mutex g_DataMutex;

    // Functions
    void Update( );
    void RenderRadar( );
    void RenderESP( );
    void RenderOverlay( );
    void RenderItemsWindow( );
    void ApplyVision360(JNIEnv* env);
    void ApplyAlwaysHit(JNIEnv* env);
    void ApplyMaxZoom(JNIEnv* env);
    void ApplyZombiesDontAttack(JNIEnv* env);
    void ApplyNoBadMoodles(JNIEnv* env, jclass isoPlayerClass, jobject localPlayerObj);
    void ApplyOptimalNutrition(JNIEnv* env, jclass isoPlayerClass, jobject localPlayerObj);
    void ApplyNoRecoil(JNIEnv* env);
     void ApplyVehicleAlwaysRun(JNIEnv* env);
     void ApplyUnlimitedAmmo(JNIEnv* env);
     void ApplyItemRepair(JNIEnv* env);
     void ApplyRemotePlayerGlow(JNIEnv* env);
     void ApplyAlwaysDay(JNIEnv* env);
     void ApplyFullBright(JNIEnv* env);
     void ApplyWorldMapAllPlayers(JNIEnv* env);
     void ApplyWorldMapLayers(JNIEnv* env);
     void ApplyRadioPositions(JNIEnv* env);
     void ApplyWorldMapTeleport(JNIEnv* env);
     void ApplyAimCircle(JNIEnv* env);
     void RenderAimCircle( );
     void ApplySilencerMP(JNIEnv* env);
} // namespace ESPRadar
