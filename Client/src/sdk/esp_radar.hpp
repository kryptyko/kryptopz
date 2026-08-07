#pragma once

#include <vector>
#include <string>
#include <mutex>
#include <Windows.h>
#include <jni.h>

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
};

struct PlayerPos {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    bool valid = false;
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
    std::string lastException;
};

namespace ESPRadar {
    // Global Config Settings
    inline bool bEnableRadar = true;
    inline bool bEnableZombieESP = true;
    inline bool bEnablePlayerESP = true;
    inline bool bEnableItems = true;
    inline bool bESPShowBoxes = true;
    inline bool bESPShowHealth = true;
    inline bool bESPShowDistance = true;
    inline float fRadarScale = 3.5f;
    inline float fESPMaxDistance = 60.0f;
    inline float fZoomFactor = 1.0f;

    inline bool bEnableHUDOverlay = true;
    inline bool bShowLocalCoords = true;
    inline bool bShowNearbyPlayersList = true;
    inline bool bShowNearbyZombiesList = true;
    inline bool bShowJNIDebug = true;

    inline JNIDebugStatus g_JNIDebug;

    // Entity lists & mutex
    inline PlayerPos g_LocalPlayerPos;
    inline std::vector<TargetEntity> g_Entities;
    inline std::mutex g_DataMutex;

    // Functions
    void Update();
    void RenderRadar();
    void RenderESP();
    void RenderOverlay();
}
