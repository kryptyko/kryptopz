#pragma once

#include <Windows.h>
#include <jni.h>
#include <mutex>
#include <string>
#include <vector>

struct TargetEntity {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float health = 1.0f;
    bool isZombie = false;
    bool isPlayer = false;
    bool isDead = false;
    bool isItem = false;
    float distance = 0.0f;
    std::string name;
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
    std::string lastException;
};

namespace ESPRadar {
    // Global Config Settings
    inline bool bEnableRadar = true;
    inline bool bEnableZombieESP = true;
    inline bool bEnablePlayerESP = true;
    inline bool bEnableItems = true;
    inline bool bESPShowBoxes = true;

    // Player Hacks
    inline bool bUnlimitedCarry = false;
    inline bool bGodMode = false;
    inline bool bHealthCheat = false;
    inline bool bAlwaysHeadshot = false;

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
        if (cat == "Melee")
            return bFilterMelee;
        if (cat == "Firearm")
            return bFilterFirearms;
        if (cat == "Ammo")
            return bFilterAmmo;
        if (cat == "Food")
            return bFilterFood;
        if (cat == "FirstAid")
            return bFilterMedical;
        if (cat == "Literature")
            return bFilterLiterature;
        if (cat == "Clothing")
            return bFilterClothing;
        return bFilterOther;
    }

    inline bool bESPShowHealth = true;
    inline bool bESPShowDistance = true;
    inline float fRadarScale = 3.5f;
    inline float fESPMaxDistance = 60.0f;
    inline float fZoomFactor = 1.0f;

    inline bool bEnableHUDOverlay = true;
    inline bool bShowLocalCoords = true;
    inline bool bShowNearbyPlayersList = true;
    inline bool bShowNearbyZombiesList = true;
    inline bool bShowMapPlayersList = true;
    inline bool bShowJNIDebug = true;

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
} // namespace ESPRadar
