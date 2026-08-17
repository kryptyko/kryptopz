#include "esp_radar.hpp"
#include "../dependencies/imgui/imgui.h"
#include "../dependencies/imgui/imgui_internal.h"
#include "globals.hpp"
#include "kryptopz_java.hpp"
#include "kryptopz_sdk.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <random>

// Telemetria anti-fuga: memoria privada del proceso (tabla de local refs + nativo).
#include <windows.h>
#include <psapi.h>
#pragma comment(lib, "psapi.lib")

namespace ESPRadar {

    static std::chrono::steady_clock::time_point g_LastUpdate = std::chrono::steady_clock::now( );

    jclass FindClassSafe(JNIEnv* env, const char* name);

    // RAII guard para PushLocalFrame/PopLocalFrame. Garantiza que NINGUN local ref
    // creado despues del push sobreviva a la funcion (ni siquiera con early-returns).
    // Previene la fuga de local refs en el hilo del hook (fallback AttachCurrentThread
    // en hook_opengl.cpp nunca se detacha -> si un ref se pierde, la tabla del hilo
    // crece indefinidamente hasta OOME "local reference table overflow").
    class JNILocalFrameGuard {
    public:
        explicit JNILocalFrameGuard(JNIEnv* env, jint capacity = 128) : m_env(env), m_pushed(false) {
            if (m_env != nullptr && m_env->functions->PushLocalFrame(m_env, capacity) == JNI_OK)
                m_pushed = true;
        }
        ~JNILocalFrameGuard( ) {
            if (m_pushed)
                m_env->functions->PopLocalFrame(m_env, nullptr);
        }
        JNILocalFrameGuard(const JNILocalFrameGuard&) = delete;
        JNILocalFrameGuard& operator=(const JNILocalFrameGuard&) = delete;

    private:
        JNIEnv* m_env;
        bool m_pushed;
    };

    // Telemetria de fuga de refs: lee la memoria privada del proceso (nativo, donde
    // vive la tabla de local refs del hilo del hook) y el heap del JVM via Runtime.
    // Con los fixes de v0.3.12 esto debe permanecer plano; un crecimiento lineal
    // continuo apunta a una fuga residual. Se muestra en el HUD de debug.
    void SampleMemoryTelemetry(JNIEnv* env) {
        PROCESS_MEMORY_COUNTERS_EX pmc = { };
        if (GetProcessMemoryInfo(GetCurrentProcess( ), reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&pmc), sizeof(pmc))) {
            g_JNIDebug.procPrivateBytes = pmc.PrivateUsage;
            if (pmc.PrivateUsage > g_JNIDebug.procPrivateBytesPeak)
                g_JNIDebug.procPrivateBytesPeak = pmc.PrivateUsage;
        }

        // Heap del JVM via Runtime.getRuntime().totalMemory()/freeMemory() (cache global).
        static jclass s_runtimeClass = nullptr;
        static jobject s_runtimeObj = nullptr;
        static jmethodID s_totalMem = nullptr;
        static jmethodID s_freeMem = nullptr;
        if (env != nullptr) {
            if (s_runtimeClass == nullptr) {
                jclass localClass = FindClassSafe(env, "java/lang/Runtime");
                if (localClass != nullptr) {
                    s_runtimeClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                    env->DeleteLocalRef(localClass);
                }
            }
            if (s_runtimeClass != nullptr && s_runtimeObj == nullptr) {
                jmethodID getRuntime = env->GetStaticMethodID(s_runtimeClass, "getRuntime", "()Ljava/lang/Runtime;");
                env->ExceptionClear( );
                if (getRuntime != nullptr) {
                    jobject localRt = env->CallStaticObjectMethod(s_runtimeClass, getRuntime);
                    env->ExceptionClear( );
                    if (localRt != nullptr) {
                        s_runtimeObj = env->NewGlobalRef(localRt);
                        env->DeleteLocalRef(localRt);
                    }
                }
            }
            if (s_runtimeClass != nullptr && s_totalMem == nullptr) {
                s_totalMem = env->GetMethodID(s_runtimeClass, "totalMemory", "()J");
                env->ExceptionClear( );
            }
            if (s_runtimeClass != nullptr && s_freeMem == nullptr) {
                s_freeMem = env->GetMethodID(s_runtimeClass, "freeMemory", "()J");
                env->ExceptionClear( );
            }
            if (s_runtimeObj != nullptr && s_totalMem != nullptr && s_freeMem != nullptr) {
                jlong total = env->functions->CallLongMethod(env, s_runtimeObj, s_totalMem);
                env->ExceptionClear( );
                jlong free = env->functions->CallLongMethod(env, s_runtimeObj, s_freeMem);
                env->ExceptionClear( );
                g_JNIDebug.jvmHeapTotal = static_cast<size_t>(total);
                g_JNIDebug.jvmHeapUsed = static_cast<size_t>(total - free);
            }
        }
    }

    jclass FindClassSafe(JNIEnv* env, const char* name) {
        jclass found = env->FindClass(name);
        if (found != nullptr)
            return found;
        env->ExceptionClear( );

        jclass threadClass = env->FindClass("java/lang/Thread");
        if (!threadClass) {
            env->ExceptionClear( );
            return nullptr;
        }

        jmethodID currentThreadMethod = env->GetStaticMethodID(threadClass, "currentThread", "()Ljava/lang/Thread;");
        if (!currentThreadMethod) {
            env->DeleteLocalRef(threadClass);
            env->ExceptionClear( );
            return nullptr;
        }

        jobject currentThread = env->CallStaticObjectMethod(threadClass, currentThreadMethod);
        if (!currentThread) {
            env->DeleteLocalRef(threadClass);
            env->ExceptionClear( );
            return nullptr;
        }

        jmethodID getContextClassLoaderMethod = env->GetMethodID(threadClass, "getContextClassLoader", "()Ljava/lang/ClassLoader;");
        if (!getContextClassLoaderMethod) {
            env->DeleteLocalRef(currentThread);
            env->DeleteLocalRef(threadClass);
            env->ExceptionClear( );
            return nullptr;
        }

        jobject classLoader = env->CallObjectMethod(currentThread, getContextClassLoaderMethod);
        if (!classLoader) {
            env->DeleteLocalRef(currentThread);
            env->DeleteLocalRef(threadClass);
            env->ExceptionClear( );
            return nullptr;
        }

        jclass classLoaderClass = env->FindClass("java/lang/ClassLoader");
        if (!classLoaderClass) {
            env->DeleteLocalRef(classLoader);
            env->DeleteLocalRef(currentThread);
            env->DeleteLocalRef(threadClass);
            env->ExceptionClear( );
            return nullptr;
        }

        jmethodID loadClassMethod = env->GetMethodID(classLoaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
        if (!loadClassMethod) {
            env->DeleteLocalRef(classLoaderClass);
            env->DeleteLocalRef(classLoader);
            env->DeleteLocalRef(currentThread);
            env->DeleteLocalRef(threadClass);
            env->ExceptionClear( );
            return nullptr;
        }

        std::string dotName = name;
        std::replace(dotName.begin( ), dotName.end( ), '/', '.');

        jstring classNameStr = env->NewStringUTF(dotName.c_str( ));
        if (!classNameStr) {
            env->DeleteLocalRef(classLoaderClass);
            env->DeleteLocalRef(classLoader);
            env->DeleteLocalRef(currentThread);
            env->DeleteLocalRef(threadClass);
            env->ExceptionClear( );
            return nullptr;
        }

        jclass result = (jclass)env->CallObjectMethod(classLoader, loadClassMethod, classNameStr);
        env->ExceptionClear( );

        env->DeleteLocalRef(classNameStr);
        env->DeleteLocalRef(classLoaderClass);
        env->DeleteLocalRef(classLoader);
        env->DeleteLocalRef(currentThread);
        env->DeleteLocalRef(threadClass);

        return result;
    }

    void Update( ) {
        g_JNIDebug.jvmHooked = (pJVM != nullptr);
        g_JNIDebug.jvmAddr = reinterpret_cast<uintptr_t>(pJVM);

        if (pJVM == nullptr)
            return;

        auto now = std::chrono::steady_clock::now( );
        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - g_LastUpdate).count( ) < 50)
            return;
        g_LastUpdate = now;

        // Eviccion TTL del cache de ultima posicion de jugadores: las entradas cuyo
        // lastSeen quedo atras mas de fMapPlayersCacheTTL se descartan (evita que un
        // jugador desconectado quede "pegado" en el mapa M / HUD).
        {
            std::lock_guard<std::mutex> cacheLock(g_DataMutex);
            if (!g_MapPlayerCache.empty( )) {
                auto cutoff = now - std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                       std::chrono::duration<float>(fMapPlayersCacheTTL));
                for (auto it = g_MapPlayerCache.begin( ); it != g_MapPlayerCache.end( );) {
                    if (it->second.lastSeen < cutoff) {
                        it = g_MapPlayerCache.erase(it);
                    } else {
                        ++it;
                    }
                }
            }
        }

        JNIEnv* env = nullptr;
        bool attached = false;

        if (pJVM->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_8) == JNI_OK) {
            attached = true;
        } else if (pJVM->AttachCurrentThread(reinterpret_cast<void**>(&env), nullptr) == JNI_OK) {
            attached = true;
        }

        g_JNIDebug.jniAttached = attached;
        g_JNIDebug.jniAddr = reinterpret_cast<uintptr_t>(env);

        if (!attached)
            return;

        // Blindaje: todo local ref creado en este tick se libera al salir (incl. early-returns).
        // Capacidad 256: el escaneo de items (1x/s) crea varios refs por cuadricula.
        JNILocalFrameGuard frameGuard(env, 256);

        // Telemetria anti-fuga: memoria privada del proceso + heap JVM (HUD de debug).
        SampleMemoryTelemetry(env);

        auto checkException = [env](const char* context = "") {
            if (env->ExceptionCheck( )) {
                jthrowable ex = env->ExceptionOccurred( );
                env->ExceptionClear( );
                if (ex != nullptr) {
                    jclass exClass = env->GetObjectClass(ex);
                    jmethodID toString = env->GetMethodID(exClass, "toString", "()Ljava/lang/String;");
                    if (toString != nullptr) {
                        jstring errMsg = (jstring)env->CallObjectMethod(ex, toString);
                        if (errMsg != nullptr) {
                            const char* msgStr = env->GetStringUTFChars(errMsg, nullptr);
                            if (msgStr != nullptr) {
                                std::string errFull = std::string(context) + ": " + msgStr;
                                g_JNIDebug.lastException = errFull.substr(0, 100);
                                env->ReleaseStringUTFChars(errMsg, msgStr);
                            }
                            env->DeleteLocalRef(errMsg);
                        }
                    }
                    env->DeleteLocalRef(exClass);
                    env->DeleteLocalRef(ex);
                } else {
                    g_JNIDebug.lastException = std::string(context) + ": Unknown Exception";
                }
                return true;
            }
            return false;
        };

        jclass isoPlayerClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
        if (checkException( ) || isoPlayerClass == nullptr) {
            g_JNIDebug.playerInstanceValid = false;
            return;
        }

        jmethodID getInstanceMethod = env->GetStaticMethodID(isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
        if (checkException( ) || getInstanceMethod == nullptr) {
            env->DeleteLocalRef(isoPlayerClass);
            g_JNIDebug.playerInstanceValid = false;
            return;
        }

        jobject localPlayerObj = env->CallStaticObjectMethod(isoPlayerClass, getInstanceMethod);
        if (checkException( ) || localPlayerObj == nullptr) {
            env->DeleteLocalRef(isoPlayerClass);
            g_JNIDebug.playerInstanceValid = false;
            std::lock_guard<std::mutex> lock(g_DataMutex);
            g_LocalPlayerPos.valid = false;
            return;
        }

        g_JNIDebug.playerInstanceValid = true;

        // Nota: No Bad Moodles ya no se llama desde aqui (50ms). Paso a por-frame
        // desde hkWglSwapBuffers (patron ApplyAlwaysDay) para cerrar el flick que
        // producia el re-sync ~1s del server (PlayerStatsPacket -> Stats.load).

        // Optimal Calories / Weight: mantener la nutricion en valores optimos (50ms).
        ApplyOptimalNutrition(env, isoPlayerClass, localPlayerObj);

        if (bUnlimitedCarry) {
            jmethodID setMaxWeightMethod = env->GetMethodID(isoPlayerClass, "setMaxWeight", "(I)V");
            if (setMaxWeightMethod != nullptr) {
                env->CallVoidMethod(localPlayerObj, setMaxWeightMethod, 999999);
                checkException("CallVoidMethod setMaxWeight");
            }
            jmethodID getInventoryMethod = env->GetMethodID(isoPlayerClass, "getInventory", "()Lzombie/inventory/ItemContainer;");
            if (getInventoryMethod != nullptr) {
                jobject playerInvObj = env->CallObjectMethod(localPlayerObj, getInventoryMethod);
                if (playerInvObj != nullptr) {
                    jclass itemContainerClass = env->GetObjectClass(playerInvObj);
                    if (itemContainerClass != nullptr) {
                        jmethodID setCapacityMethod = env->GetMethodID(itemContainerClass, "setCapacity", "(I)V");
                        if (setCapacityMethod != nullptr) {
                            env->CallVoidMethod(playerInvObj, setCapacityMethod, 999999);
                        }
                        env->DeleteLocalRef(itemContainerClass);
                    }
                    env->DeleteLocalRef(playerInvObj);
                }
            }
            checkException("Unlimited Carry execution");
        }

        // Maintain cheats via direct EnumSet modification (bypasses Role.hasCapability check)
        if (bGodMode) {
            KryptopzSDK::Bindings::Player::SetCheatDirect("GOD_MODE", true);
        }
        if (bHealthCheat) {
            KryptopzSDK::Bindings::Player::SetCheatDirect("HEALTH", true);
        }

        // Always Headshot cheat: force critical hit on local player via JNI.
        // Siempre 100% (critica fija): el flag solo se escribe en los bordes del swing
        // (idle o inicio de la animacion), nunca durante el swing, para no interrumpir
        // la animacion del golpe.
        if (bAlwaysHeadshot) {
            jmethodID setCriticalHitMethod = env->GetMethodID(isoPlayerClass, "setCriticalHit", "(Z)V");
            jmethodID isAttackAnimMethod = env->GetMethodID(isoPlayerClass, "isPerformingAttackAnimation", "()Z");
            if (!checkException("GetMethodID setCriticalHit/isPerformingAttackAnimation")
                && setCriticalHitMethod != nullptr && isAttackAnimMethod != nullptr) {
                static bool bLastAttacking = false;
                static jboolean lastCrit = (jboolean)1;

                bool attacking = env->CallBooleanMethod(localPlayerObj, isAttackAnimMethod) != 0;
                if (!attacking) {
                    // Idle: fijar critica y aplicarla (estable) para el proximo golpe.
                    lastCrit = (jboolean)1;
                    env->CallVoidMethod(localPlayerObj, setCriticalHitMethod, lastCrit);
                    bLastAttacking = false;
                } else if (!bLastAttacking) {
                    // El swing acaba de empezar: reaplicar una vez el valor decidido y sostenerlo.
                    env->CallVoidMethod(localPlayerObj, setCriticalHitMethod, lastCrit);
                    bLastAttacking = true;
                }
                checkException("CallVoidMethod setCriticalHit");
            }
        }

        // Verify Always Headshot: read back isCriticalHit() from the local player
        g_JNIDebug.criticalHitCheatOn = bAlwaysHeadshot;
        {
            jmethodID isCriticalHitMethod = env->GetMethodID(isoPlayerClass, "isCriticalHit", "()Z");
            if (!checkException("GetMethodID isCriticalHit") && isCriticalHitMethod != nullptr) {
                g_JNIDebug.criticalHitActive = env->CallBooleanMethod(localPlayerObj, isCriticalHitMethod) != 0;
                checkException("CallBooleanMethod isCriticalHit");
            } else {
                g_JNIDebug.criticalHitActive = false;
            }
        }

        // Fetch current game zoom level
        jclass coreClass = FindClassSafe(env, "zombie/core/Core");
        if (coreClass != nullptr) {
            jmethodID getCoreInstanceMethod = env->GetStaticMethodID(coreClass, "getInstance", "()Lzombie/core/Core;");
            if (!checkException("GetStaticMethodID Core.getInstance") && getCoreInstanceMethod != nullptr) {
                jobject coreInstance = env->CallStaticObjectMethod(coreClass, getCoreInstanceMethod);
                if (!checkException("CallStaticObjectMethod Core.getInstance") && coreInstance != nullptr) {
                    jmethodID getZoomMethod = env->GetMethodID(coreClass, "getZoom", "(I)F");
                    if (!checkException("GetMethodID Core.getZoom") && getZoomMethod != nullptr) {
                        float zoom = env->CallFloatMethod(coreInstance, getZoomMethod, 0); // 0 = local player index
                        if (!checkException("CallFloatMethod Core.getZoom") && zoom > 0.1f && zoom < 5.0f) {
                            fZoomFactor = zoom;
                        }
                    }
                    env->DeleteLocalRef(coreInstance);
                }
            }
            env->DeleteLocalRef(coreClass);
        }

        // Fetch current camera offsets (player is NOT always at screen center)
        jclass isoCameraClass = FindClassSafe(env, "zombie/iso/IsoCamera");
        if (isoCameraClass != nullptr) {
            jmethodID getOffXMethod = env->GetStaticMethodID(isoCameraClass, "getOffX", "()F");
            jmethodID getOffYMethod = env->GetStaticMethodID(isoCameraClass, "getOffY", "()F");
            if (!checkException("GetStaticMethodID IsoCamera.getOffX/getOffY") && getOffXMethod != nullptr && getOffYMethod != nullptr) {
                float offX = env->functions->CallStaticFloatMethod(env, isoCameraClass, getOffXMethod);
                float offY = env->functions->CallStaticFloatMethod(env, isoCameraClass, getOffYMethod);
                if (!checkException("CallStaticFloatMethod IsoCamera.getOffX/getOffY")) {
                    g_CameraOffX = offX;
                    g_CameraOffY = offY;
                }
            }
            env->DeleteLocalRef(isoCameraClass);
        }

        jmethodID getXMethod = env->GetMethodID(isoPlayerClass, "getX", "()F");
        jmethodID getYMethod = env->GetMethodID(isoPlayerClass, "getY", "()F");
        jmethodID getZMethod = env->GetMethodID(isoPlayerClass, "getZ", "()F");

        if (checkException( ) || getXMethod == nullptr || getYMethod == nullptr || getZMethod == nullptr) {
            env->DeleteLocalRef(localPlayerObj);
            env->DeleteLocalRef(isoPlayerClass);
            return;
        }

        float px = env->CallFloatMethod(localPlayerObj, getXMethod);
        float py = env->CallFloatMethod(localPlayerObj, getYMethod);
        float pz = env->CallFloatMethod(localPlayerObj, getZMethod);
        checkException( );

        {
            std::lock_guard<std::mutex> lock(g_DataMutex);
            g_LocalPlayerPos.x = px;
            g_LocalPlayerPos.y = py;
            g_LocalPlayerPos.z = pz;
            g_LocalPlayerPos.valid = true;
        }

        std::vector<TargetEntity> newEntities;
        std::vector<ContainerItemData> newContainerItems;

        jclass isoWorldClass = FindClassSafe(env, "zombie/iso/IsoWorld");
        if (!checkException("FindClass IsoWorld") && isoWorldClass != nullptr) {
            jfieldID instanceField = env->GetStaticFieldID(isoWorldClass, "instance", "Lzombie/iso/IsoWorld;");
            if (!checkException("GetStaticFieldID instance") && instanceField != nullptr) {
                jobject isoWorldObj = env->GetStaticObjectField(isoWorldClass, instanceField);
                if (!checkException("GetStaticObjectField instance") && isoWorldObj != nullptr) {
                    jclass isoCellClass = FindClassSafe(env, "zombie/iso/IsoCell");
                    jobject currentCellObj = nullptr;

                    jfieldID currentCellField = env->GetFieldID(isoWorldClass, "currentCell", "Lzombie/iso/IsoCell;");
                    if (!checkException("GetFieldID currentCell") && currentCellField != nullptr) {
                        currentCellObj = env->GetObjectField(isoWorldObj, currentCellField);
                        checkException("GetObjectField currentCell");
                    }

                    if (currentCellObj == nullptr) {
                        jmethodID getCellMethod = env->GetMethodID(isoWorldClass, "getCell", "()Lzombie/iso/IsoCell;");
                        if (!checkException("GetMethodID getCell") && getCellMethod != nullptr) {
                            currentCellObj = env->CallObjectMethod(isoWorldObj, getCellMethod);
                            checkException("CallObjectMethod getCell");
                        }
                    }

                    if (currentCellObj != nullptr && isoCellClass != nullptr) {
                        g_JNIDebug.currentCellValid = true;

                        // 1. Scan IsoCell.getZombieList()
                        jmethodID getZombieListMethod = env->GetMethodID(isoCellClass, "getZombieList", "()Ljava/util/ArrayList;");
                        if (!checkException("GetMethodID getZombieList") && getZombieListMethod != nullptr) {
                            jobject zombieListObj = env->CallObjectMethod(currentCellObj, getZombieListMethod);
                            if (!checkException("CallObjectMethod getZombieList") && zombieListObj != nullptr) {
                                jclass arrayListClass = FindClassSafe(env, "java/util/ArrayList");
                                jmethodID sizeMethod = env->GetMethodID(arrayListClass, "size", "()I");
                                jmethodID getMethod = env->GetMethodID(arrayListClass, "get", "(I)Ljava/lang/Object;");

                                if (!checkException("GetMethodID ArrayList.size/get") && sizeMethod != nullptr && getMethod != nullptr) {
                                    int count = env->CallIntMethod(zombieListObj, sizeMethod);
                                    checkException("CallIntMethod size");
                                    g_JNIDebug.zombieListSize = count;
                                    count = (std::min)(count, 150);

                                    jclass isoZombieClass = FindClassSafe(env, "zombie/characters/IsoZombie");
                                    if (!checkException("FindClass IsoZombie") && isoZombieClass != nullptr) {
                                        jmethodID zGetX = env->GetMethodID(isoZombieClass, "getX", "()F");
                                        jmethodID zGetY = env->GetMethodID(isoZombieClass, "getY", "()F");
                                        jmethodID zGetZ = env->GetMethodID(isoZombieClass, "getZ", "()F");
                                        jmethodID zGetHealth = env->GetMethodID(isoZombieClass, "getHealth", "()F");
                                        jmethodID zIsDead = env->GetMethodID(isoZombieClass, "isDead", "()Z");
                                        jmethodID zGetID = env->GetMethodID(isoZombieClass, "getID", "()I");
                                        checkException("GetMethodID IsoZombie getters");

                                        for (int i = 0; i < count; ++i) {
                                            jobject zombieObj = env->CallObjectMethod(zombieListObj, getMethod, i);
                                            if (checkException("CallObjectMethod ArrayList.get (Zombie)") || zombieObj == nullptr)
                                                continue;

                                            bool dead = false;
                                            if (zIsDead != nullptr) {
                                                dead = env->CallBooleanMethod(zombieObj, zIsDead);
                                                checkException("CallBooleanMethod isDead (Zombie)");
                                            }

                                            if (!dead) {
                                                float zx = (zGetX != nullptr) ? env->CallFloatMethod(zombieObj, zGetX) : 0.0f;
                                                float zy = (zGetY != nullptr) ? env->CallFloatMethod(zombieObj, zGetY) : 0.0f;
                                                float zz = (zGetZ != nullptr) ? env->CallFloatMethod(zombieObj, zGetZ) : 0.0f;
                                                checkException("CallFloatMethod getX/Y/Z (Zombie)");

                                                float zhealth = (zGetHealth != nullptr) ? env->CallFloatMethod(zombieObj, zGetHealth) : 1.0f;
                                                checkException("CallFloatMethod getHealth (Zombie)");

                                                int zid = (zGetID != nullptr) ? env->CallIntMethod(zombieObj, zGetID) : 0;
                                                checkException("CallIntMethod getID (Zombie)");

                                                float dx = zx - px;
                                                float dy = zy - py;
                                                float dist = std::sqrt(dx * dx + dy * dy);

                                                if (dist <= fESPMaxDistance) {
                                                    TargetEntity ent;
                                                    ent.x = zx;
                                                    ent.y = zy;
                                                    ent.z = zz;
                                                    ent.health = zhealth;
                                                    ent.javaId = zid;
                                                    ent.isZombie = true;
                                                    ent.isPlayer = false;
                                                    ent.isDead = false;
                                                    ent.distance = dist;
                                                    ent.name = "Zombie";
                                                    newEntities.push_back(ent);
                                                }
                                            }
                                            env->DeleteLocalRef(zombieObj);
                                        }
                                        env->DeleteLocalRef(isoZombieClass);
                                    }
                                }
                                if (arrayListClass != nullptr)
                                    env->DeleteLocalRef(arrayListClass);
                                env->DeleteLocalRef(zombieListObj);
                            }
                        }

                        // 2. Scan IsoCell.getObjectList() (Set<IsoMovingObject>) for any additional zombies
                        jmethodID getObjectListMethod = env->GetMethodID(isoCellClass, "getObjectList", "()Ljava/util/Set;");
                        if (!checkException("GetMethodID getObjectList") && getObjectListMethod != nullptr) {
                            jobject objectSetObj = env->CallObjectMethod(currentCellObj, getObjectListMethod);
                            if (!checkException("CallObjectMethod getObjectList") && objectSetObj != nullptr) {
                                jclass setClass = FindClassSafe(env, "java/util/Set");
                                jmethodID toArrayMethod = (setClass != nullptr) ? env->GetMethodID(setClass, "toArray", "()[Ljava/lang/Object;") : nullptr;
                                if (!checkException("GetMethodID Set.toArray") && toArrayMethod != nullptr) {
                                    jobjectArray objArray = (jobjectArray)env->CallObjectMethod(objectSetObj, toArrayMethod);
                                    if (!checkException("CallObjectMethod toArray") && objArray != nullptr) {
                                        jsize objCount = env->GetArrayLength(objArray);
                                        g_JNIDebug.objectListSize = (int)objCount;

                                        jclass isoZombieClass = FindClassSafe(env, "zombie/characters/IsoZombie");
                                        jmethodID zGetX = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "getX", "()F") : nullptr;
                                        jmethodID zGetY = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "getY", "()F") : nullptr;
                                        jmethodID zGetZ = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "getZ", "()F") : nullptr;
                                        jmethodID zGetHealth = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "getHealth", "()F") : nullptr;
                                        jmethodID zIsDead = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "isDead", "()Z") : nullptr;
                                        jmethodID zGetID = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "getID", "()I") : nullptr;
                                        checkException("GetMethodID IsoZombie getters (Set)");

                                        for (jsize i = 0; i < objCount; i++) {
                                            jobject obj = env->GetObjectArrayElement(objArray, i);
                                            if (checkException("GetObjectArrayElement (Set)") || obj == nullptr)
                                                continue;

                                            if (isoZombieClass != nullptr && env->IsInstanceOf(obj, isoZombieClass)) {
                                                bool dead = false;
                                                if (zIsDead != nullptr) {
                                                    dead = env->CallBooleanMethod(obj, zIsDead);
                                                    checkException("CallBooleanMethod isDead (Set)");
                                                }

                                                if (!dead) {
                                                    float zx = (zGetX != nullptr) ? env->CallFloatMethod(obj, zGetX) : 0.0f;
                                                    float zy = (zGetY != nullptr) ? env->CallFloatMethod(obj, zGetY) : 0.0f;
                                                    float zz = (zGetZ != nullptr) ? env->CallFloatMethod(obj, zGetZ) : 0.0f;
                                                    checkException("CallFloatMethod getX/Y/Z (Set)");

                                                    float zhealth = (zGetHealth != nullptr) ? env->CallFloatMethod(obj, zGetHealth) : 1.0f;
                                                    checkException("CallFloatMethod getHealth (Set)");

                                                    int zid = (zGetID != nullptr) ? env->CallIntMethod(obj, zGetID) : 0;
                                                    checkException("CallIntMethod getID (Set)");

                                                    // Avoid duplicates if already added from zombieList
                                                    bool exists = false;
                                                    for (const auto& existing : newEntities) {
                                                        if (existing.isZombie && std::abs(existing.x - zx) < 0.1f && std::abs(existing.y - zy) < 0.1f) {
                                                            exists = true;
                                                            break;
                                                        }
                                                    }

                                                    if (!exists) {
                                                        float dx = zx - px;
                                                        float dy = zy - py;
                                                        float dist = std::sqrt(dx * dx + dy * dy);

                                                        if (dist <= fESPMaxDistance) {
                                                            TargetEntity ent;
                                                            ent.x = zx;
                                                            ent.y = zy;
                                                            ent.z = zz;
                                                            ent.health = zhealth;
                                                            ent.javaId = zid;
                                                            ent.isZombie = true;
                                                            ent.isPlayer = false;
                                                            ent.isDead = false;
                                                            ent.distance = dist;
                                                            ent.name = "Zombie";
                                                            newEntities.push_back(ent);
                                                        }
                                                    }
                                                }
                                            }
                                            env->DeleteLocalRef(obj);
                                        }
                                        if (isoZombieClass != nullptr)
                                            env->DeleteLocalRef(isoZombieClass);
                                        env->DeleteLocalRef(objArray);
                                    }
                                }
                                if (setClass != nullptr)
                                    env->DeleteLocalRef(setClass);
                                env->DeleteLocalRef(objectSetObj);
                            }
                        }

                        // 3. Scan GameClient.IDToZombieMap for remote/network zombies
                        jclass gameClientClass = FindClassSafe(env, "zombie/network/GameClient");
                        if (!checkException("FindClass GameClient") && gameClientClass != nullptr) {
                            jfieldID mapField = env->GetStaticFieldID(gameClientClass, "IDToZombieMap", "Lgnu/trove/map/hash/TShortObjectHashMap;");
                            if (!checkException("GetStaticFieldID IDToZombieMap") && mapField != nullptr) {
                                jobject mapObj = env->GetStaticObjectField(gameClientClass, mapField);
                                if (!checkException("GetStaticObjectField IDToZombieMap") && mapObj != nullptr) {
                                    jclass mapClass = env->GetObjectClass(mapObj);
                                    jmethodID valuesMethod = env->GetMethodID(mapClass, "values", "()[Ljava/lang/Object;");
                                    if (!checkException("GetMethodID TShortObjectHashMap.values") && valuesMethod != nullptr) {
                                        jobjectArray objArray = (jobjectArray)env->CallObjectMethod(mapObj, valuesMethod);
                                        if (!checkException("CallObjectMethod values") && objArray != nullptr) {
                                            jsize objCount = env->GetArrayLength(objArray);
                                            g_JNIDebug.zombieListSize += objCount; // Optionally update debug

                                            jclass isoZombieClass = FindClassSafe(env, "zombie/characters/IsoZombie");
                                            jmethodID zGetX = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "getX", "()F") : nullptr;
                                            jmethodID zGetY = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "getY", "()F") : nullptr;
                                            jmethodID zGetZ = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "getZ", "()F") : nullptr;
                                            jmethodID zGetHealth = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "getHealth", "()F") : nullptr;
                                            jmethodID zIsDead = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "isDead", "()Z") : nullptr;
                                            jmethodID zGetID = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "getID", "()I") : nullptr;
                                            checkException("GetMethodID IsoZombie getters (IDToZombieMap)");

                                            for (jsize i = 0; i < objCount; i++) {
                                                jobject obj = env->GetObjectArrayElement(objArray, i);
                                                if (checkException("GetObjectArrayElement (IDToZombieMap)") || obj == nullptr)
                                                    continue;

                                                if (isoZombieClass != nullptr && env->IsInstanceOf(obj, isoZombieClass)) {
                                                    bool dead = false;
                                                    if (zIsDead != nullptr) {
                                                        dead = env->CallBooleanMethod(obj, zIsDead);
                                                        checkException("CallBooleanMethod isDead (IDToZombieMap)");
                                                    }

                                                    if (!dead) {
                                                        float zx = (zGetX != nullptr) ? env->CallFloatMethod(obj, zGetX) : 0.0f;
                                                        float zy = (zGetY != nullptr) ? env->CallFloatMethod(obj, zGetY) : 0.0f;
                                                        float zz = (zGetZ != nullptr) ? env->CallFloatMethod(obj, zGetZ) : 0.0f;
                                                        checkException("CallFloatMethod getX/Y/Z (IDToZombieMap)");

                                                        float zhealth = (zGetHealth != nullptr) ? env->CallFloatMethod(obj, zGetHealth) : 1.0f;
                                                        checkException("CallFloatMethod getHealth (IDToZombieMap)");

                                                        int zid = (zGetID != nullptr) ? env->CallIntMethod(obj, zGetID) : 0;
                                                        checkException("CallIntMethod getID (IDToZombieMap)");

                                                        // Avoid duplicates
                                                        bool exists = false;
                                                        for (const auto& existing : newEntities) {
                                                            if (existing.isZombie && std::abs(existing.x - zx) < 0.1f && std::abs(existing.y - zy) < 0.1f) {
                                                                exists = true;
                                                                break;
                                                            }
                                                        }

                                                        if (!exists) {
                                                            float dx = zx - px;
                                                            float dy = zy - py;
                                                            float dist = std::sqrt(dx * dx + dy * dy);

                                                            if (dist <= fESPMaxDistance) {
                                                                TargetEntity ent;
                                                                ent.x = zx;
                                                                ent.y = zy;
                                                                ent.z = zz;
                                                                ent.health = zhealth;
                                                                ent.javaId = zid;
                                                                ent.isZombie = true;
                                                                ent.isPlayer = false;
                                                                ent.isDead = false;
                                                                ent.distance = dist;
                                                                ent.name = "Zombie";
                                                                newEntities.push_back(ent);
                                                            }
                                                        }
                                                    }
                                                }
                                                env->DeleteLocalRef(obj);
                                            }
                                            if (isoZombieClass != nullptr)
                                                env->DeleteLocalRef(isoZombieClass);
                                            env->DeleteLocalRef(objArray);
                                        }
                                    }
                                    env->DeleteLocalRef(mapClass);
                                    env->DeleteLocalRef(mapObj);
                                }
                            }
                            env->DeleteLocalRef(gameClientClass);
                        }

                        // Fetch Nearby Players from GameClient.IDToPlayerMap
                        jclass gameClientClass2 = FindClassSafe(env, "zombie/network/GameClient");
                        if (!checkException("FindClass GameClient (Players)") && gameClientClass2 != nullptr) {
                            jfieldID playerMapField = env->GetStaticFieldID(gameClientClass2, "IDToPlayerMap", "Ljava/util/HashMap;");
                            if (!checkException("GetStaticFieldID IDToPlayerMap") && playerMapField != nullptr) {
                                jobject playerMapObj = env->GetStaticObjectField(gameClientClass2, playerMapField);
                                if (!checkException("GetStaticObjectField IDToPlayerMap") && playerMapObj != nullptr) {
                                    jclass hashMapClass = FindClassSafe(env, "java/util/HashMap");
                                    jmethodID valuesMethod = env->GetMethodID(hashMapClass, "values", "()Ljava/util/Collection;");
                                    if (!checkException("GetMethodID HashMap.values") && valuesMethod != nullptr) {
                                        jobject collectionObj = env->CallObjectMethod(playerMapObj, valuesMethod);
                                        if (!checkException("CallObjectMethod values (Players)") && collectionObj != nullptr) {
                                            jclass collectionClass = FindClassSafe(env, "java/util/Collection");
                                            jmethodID toArrayMethod = env->GetMethodID(collectionClass, "toArray", "()[Ljava/lang/Object;");
                                            if (!checkException("GetMethodID Collection.toArray") && toArrayMethod != nullptr) {
                                                jobjectArray objArray = (jobjectArray)env->CallObjectMethod(collectionObj, toArrayMethod);
                                                if (!checkException("CallObjectMethod toArray (Players)") && objArray != nullptr) {
                                                    jsize pCount = env->GetArrayLength(objArray);
                                                    g_JNIDebug.playerCount = pCount;

                                                    jmethodID pGetX = env->GetMethodID(isoPlayerClass, "getX", "()F");
                                                    jmethodID pGetY = env->GetMethodID(isoPlayerClass, "getY", "()F");
                                                    jmethodID pGetZ = env->GetMethodID(isoPlayerClass, "getZ", "()F");
                                                    jmethodID pGetHealth = env->GetMethodID(isoPlayerClass, "getHealth", "()F");
                                                    jmethodID getUsernameMethod = env->GetMethodID(isoPlayerClass, "getUsername", "()Ljava/lang/String;");
                                                    jmethodID pGetOnlineID = env->GetMethodID(isoPlayerClass, "getOnlineID", "()S");
                                                    jmethodID pIsInvisible = env->GetMethodID(isoPlayerClass, "isInvisible", "()Z");
                                                    jmethodID pIsDisguised = env->GetMethodID(isoPlayerClass, "isDisguised", "()Z");
                                                    checkException("GetMethodID IsoPlayer getters");

                                                    std::vector<WorldMapPlayerData> mapPlayers;

                                                    for (jsize i = 0; i < pCount; ++i) {
                                                        jobject pObj = env->GetObjectArrayElement(objArray, i);
                                                        if (checkException("GetObjectArrayElement (Player)") || pObj == nullptr)
                                                            continue;

                                                        if (env->IsSameObject(pObj, localPlayerObj)) {
                                                            env->DeleteLocalRef(pObj);
                                                            continue;
                                                        }

                                                        float plx = (pGetX != nullptr) ? env->CallFloatMethod(pObj, pGetX) : 0.0f;
                                                        float ply = (pGetY != nullptr) ? env->CallFloatMethod(pObj, pGetY) : 0.0f;
                                                        float plz = (pGetZ != nullptr) ? env->CallFloatMethod(pObj, pGetZ) : 0.0f;
                                                        checkException("CallFloatMethod getX/Y/Z (Player)");

                                                        float phealth = (pGetHealth != nullptr) ? env->CallFloatMethod(pObj, pGetHealth) : 100.0f;
                                                        checkException("CallFloatMethod getHealth (Player)");

                                                        std::string playerName = "Player";
                                                        if (getUsernameMethod != nullptr) {
                                                            jstring nameJStr = (jstring)env->CallObjectMethod(pObj, getUsernameMethod);
                                                            checkException("CallObjectMethod getUsername");
                                                            if (nameJStr != nullptr) {
                                                                const char* nameCStr = env->GetStringUTFChars(nameJStr, nullptr);
                                                                if (nameCStr != nullptr) {
                                                                    playerName = nameCStr;
                                                                    env->ReleaseStringUTFChars(nameJStr, nameCStr);
                                                                }
                                                                env->DeleteLocalRef(nameJStr);
                                                            }
                                                        }

                                                        std::string equippedWeapon = "";
                                                        jmethodID getPrimaryHandMethod = env->GetMethodID(isoPlayerClass, "getPrimaryHandItem", "()Lzombie/inventory/InventoryItem;");
                                                        if (getPrimaryHandMethod != nullptr) {
                                                            jobject itemObj = env->CallObjectMethod(pObj, getPrimaryHandMethod);
                                                            if (itemObj != nullptr) {
                                                                jclass itemClass = env->GetObjectClass(itemObj);
                                                                if (itemClass != nullptr) {
                                                                    jmethodID getNameMethod = env->GetMethodID(itemClass, "getName", "()Ljava/lang/String;");
                                                                    if (getNameMethod != nullptr) {
                                                                        jstring wNameStr = (jstring)env->CallObjectMethod(itemObj, getNameMethod);
                                                                        if (wNameStr != nullptr) {
                                                                            const char* wNameCStr = env->GetStringUTFChars(wNameStr, nullptr);
                                                                            if (wNameCStr != nullptr) {
                                                                                equippedWeapon = wNameCStr;
                                                                                env->ReleaseStringUTFChars(wNameStr, wNameCStr);
                                                                            }
                                                                            env->DeleteLocalRef(wNameStr);
                                                                        }
                                                                    }
                                                                    env->DeleteLocalRef(itemClass);
                                                                }
                                                                env->DeleteLocalRef(itemObj);
                                                            }
                                                        }
                                                        checkException("GetMethodID getPrimaryHandItem");

                                                        float dx = plx - px;
                                                        float dy = ply - py;
                                                        float dist = std::sqrt(dx * dx + dy * dy);

                                                        short oid = (pGetOnlineID != nullptr) ? (short)env->functions->CallShortMethod(env, pObj, pGetOnlineID) : 0;
                                                        bool isInvisible = (pIsInvisible != nullptr) && env->CallBooleanMethod(pObj, pIsInvisible);
                                                        bool isDisguised = (pIsDisguised != nullptr) && env->CallBooleanMethod(pObj, pIsDisguised);
                                                        checkException("CallShort/CallBoolean (MapPlayersAll)");

                                                        if (bShowMapPlayersAll || bShowAllOnMap) {
                                                            WorldMapPlayerData mp;
                                                            mp.name = playerName;
                                                            mp.x = plx;
                                                            mp.y = ply;
                                                            mp.onlineID = oid;
                                                            mp.invisible = isInvisible;
                                                            mp.disguised = isDisguised;
                                                            mapPlayers.push_back(mp);
                                                        }

                                                        // Refrescar el cache de ultima posicion conocida (siempre, no solo con
                                                        // los toggles de mapa activos): los jugadores lejanos sin sync MP salen de
                                                        // IDToPlayerMap a los 5s, pero aqui guardamos la ultima posicion vista.
                                                        if (oid != 0) {
                                                            std::lock_guard<std::mutex> cacheLock(g_DataMutex);
                                                            auto& entry = g_MapPlayerCache[oid];
                                                            entry.name = playerName;
                                                            entry.x = plx;
                                                            entry.y = ply;
                                                            entry.onlineID = oid;
                                                            entry.invisible = isInvisible;
                                                            entry.disguised = isDisguised;
                                                            entry.lastSeen = now;
                                                        }

                                                        if (dist <= fESPMaxDistance) {
                                                            TargetEntity ent;
                                                            ent.x = plx;
                                                            ent.y = ply;
                                                            ent.z = plz;
                                                            ent.health = phealth;
                                                            ent.isZombie = false;
                                                            ent.isPlayer = true;
                                                            ent.isDead = false;
                                                            ent.distance = dist;
                                                            ent.name = playerName;
                                                            ent.equippedWeapon = equippedWeapon;
                                                            newEntities.push_back(ent);
                                                        }
                                                        env->DeleteLocalRef(pObj);
                                                    }

                                                    if (bShowMapPlayersAll || bShowAllOnMap) {
                                                        std::lock_guard<std::mutex> lock(g_DataMutex);
                                                        g_MapPlayers = std::move(mapPlayers);
                                                    }
                                                    env->DeleteLocalRef(objArray);
                                                }
                                            }
                                            if (collectionClass != nullptr)
                                                env->DeleteLocalRef(collectionClass);
                                            env->DeleteLocalRef(collectionObj);
                                        }
                                    }
                                    if (hashMapClass != nullptr)
                                        env->DeleteLocalRef(hashMapClass);
                                    env->DeleteLocalRef(playerMapObj);
                                }
                            }
                            env->DeleteLocalRef(gameClientClass2);
                        }

                        // Fetch Remote Player Positions from WorldMapRemotePlayers (used by UIWorldMap)
                        if (!bShowMapPlayersAll && !bShowAllOnMap) {
                        jclass worldMapRemotePlayersClass = FindClassSafe(env, "zombie/worldMap/WorldMapRemotePlayers");
                        if (!checkException("FindClass WorldMapRemotePlayers") && worldMapRemotePlayersClass != nullptr) {
                            jfieldID instanceField = env->GetStaticFieldID(worldMapRemotePlayersClass, "instance", "Lzombie/worldMap/WorldMapRemotePlayers;");
                            if (!checkException("GetStaticFieldID WorldMapRemotePlayers.instance") && instanceField != nullptr) {
                                jobject remotePlayersObj = env->GetStaticObjectField(worldMapRemotePlayersClass, instanceField);
                                if (!checkException("GetStaticObjectField WorldMapRemotePlayers.instance") && remotePlayersObj != nullptr) {
                                    jmethodID getPlayersMethod = env->GetMethodID(worldMapRemotePlayersClass, "getPlayers", "()Ljava/util/ArrayList;");
                                    if (!checkException("GetMethodID getPlayers") && getPlayersMethod != nullptr) {
                                        jobject playerListObj = env->CallObjectMethod(remotePlayersObj, getPlayersMethod);
                                        if (!checkException("CallObjectMethod getPlayers") && playerListObj != nullptr) {
                                            jclass arrayListClass2 = FindClassSafe(env, "java/util/ArrayList");
                                            jmethodID sizeMethod2 = (arrayListClass2 != nullptr) ? env->GetMethodID(arrayListClass2, "size", "()I") : nullptr;
                                            jmethodID getMethod2 = (arrayListClass2 != nullptr) ? env->GetMethodID(arrayListClass2, "get", "(I)Ljava/lang/Object;") : nullptr;
                                            if (!checkException("GetMethodID ArrayList (MapPlayers)") && sizeMethod2 != nullptr && getMethod2 != nullptr) {
                                                jint mapPlayerCount = env->CallIntMethod(playerListObj, sizeMethod2);
                                                checkException("CallIntMethod size (MapPlayers)");

                                                jclass remotePlayerClass = FindClassSafe(env, "zombie/worldMap/WorldMapRemotePlayer");
                                                jmethodID rpGetUsername = (remotePlayerClass != nullptr) ? env->GetMethodID(remotePlayerClass, "getUsername", "()Ljava/lang/String;") : nullptr;
                                                jmethodID rpGetX = (remotePlayerClass != nullptr) ? env->GetMethodID(remotePlayerClass, "getX", "()F") : nullptr;
                                                jmethodID rpGetY = (remotePlayerClass != nullptr) ? env->GetMethodID(remotePlayerClass, "getY", "()F") : nullptr;
                                                jmethodID rpGetOnlineID = (remotePlayerClass != nullptr) ? env->GetMethodID(remotePlayerClass, "getOnlineID", "()S") : nullptr;
                                                jmethodID rpIsInvisible = (remotePlayerClass != nullptr) ? env->GetMethodID(remotePlayerClass, "isInvisible", "()Z") : nullptr;
                                                jmethodID rpIsDisguised = (remotePlayerClass != nullptr) ? env->GetMethodID(remotePlayerClass, "isDisguised", "()Z") : nullptr;
                                                checkException("GetMethodID WorldMapRemotePlayer getters");

                                                std::vector<WorldMapPlayerData> mapPlayers;
                                                mapPlayers.reserve(mapPlayerCount);

                                                for (jint i = 0; i < mapPlayerCount; ++i) {
                                                    jobject rpObj = env->CallObjectMethod(playerListObj, getMethod2, i);
                                                    if (checkException("CallObjectMethod get (MapPlayers)") || rpObj == nullptr)
                                                        continue;

                                                    WorldMapPlayerData pData;
                                                    pData.x = (rpGetX != nullptr) ? env->CallFloatMethod(rpObj, rpGetX) : 0.0f;
                                                    pData.y = (rpGetY != nullptr) ? env->CallFloatMethod(rpObj, rpGetY) : 0.0f;
                                                    pData.onlineID = (rpGetOnlineID != nullptr) ? (short)env->functions->CallShortMethod(env, rpObj, rpGetOnlineID) : 0;
                                                    pData.invisible = (rpIsInvisible != nullptr) && env->CallBooleanMethod(rpObj, rpIsInvisible);
                                                    pData.disguised = (rpIsDisguised != nullptr) && env->CallBooleanMethod(rpObj, rpIsDisguised);
                                                    checkException("CallFloatMethod getX/Y (MapPlayers)");

                                                    if (rpGetUsername != nullptr) {
                                                        jstring nameJStr = (jstring)env->CallObjectMethod(rpObj, rpGetUsername);
                                                        checkException("CallObjectMethod getUsername (MapPlayers)");
                                                        if (nameJStr != nullptr) {
                                                            const char* nameCStr = env->GetStringUTFChars(nameJStr, nullptr);
                                                            if (nameCStr != nullptr) {
                                                                pData.name = nameCStr;
                                                                env->ReleaseStringUTFChars(nameJStr, nameCStr);
                                                            }
                                                            env->DeleteLocalRef(nameJStr);
                                                        }
                                                    }

                                                    mapPlayers.push_back(pData);
                                                    env->DeleteLocalRef(rpObj);
                                                }

                                                {
                                                    std::lock_guard<std::mutex> lock(g_DataMutex);
                                                    g_MapPlayers = std::move(mapPlayers);
                                                }
                                            }
                                            if (arrayListClass2 != nullptr)
                                                env->DeleteLocalRef(arrayListClass2);
                                            env->DeleteLocalRef(playerListObj);
                                        }
                                    }
                                    env->DeleteLocalRef(remotePlayersObj);
                                }
                            }
                            env->DeleteLocalRef(worldMapRemotePlayersClass);
                        }
                        }

                        // Fetch World Items from Grid Squares (Throttled to 1 per second)
                        static std::vector<TargetEntity> cachedItems;
                        static std::vector<ContainerItemData> cachedContainerItems;
                        static std::chrono::steady_clock::time_point lastItemScan = std::chrono::steady_clock::now( );

                        if (bEnableItems || bShowItemsWindow) {
                            auto now = std::chrono::steady_clock::now( );
                            if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastItemScan).count( ) > 1000) {
                                lastItemScan = now;
                                cachedItems.clear( );

                                jmethodID getGridSquareMethod = env->GetMethodID(isoCellClass, "getGridSquare", "(III)Lzombie/iso/IsoGridSquare;");
                                jclass gridSquareClass = FindClassSafe(env, "zombie/iso/IsoGridSquare");
                                jmethodID getWorldObjectsMethod = (gridSquareClass != nullptr) ? env->GetMethodID(gridSquareClass, "getWorldObjects", "()Ljava/util/ArrayList;") : nullptr;
                                jmethodID getObjectsMethod = (gridSquareClass != nullptr) ? env->GetMethodID(gridSquareClass, "getObjects", "()Lzombie/util/list/PZArrayList;") : nullptr;

                                jclass arrayListClass = FindClassSafe(env, "java/util/ArrayList");
                                jmethodID sizeMethod = (arrayListClass != nullptr) ? env->GetMethodID(arrayListClass, "size", "()I") : nullptr;
                                jmethodID getMethod = (arrayListClass != nullptr) ? env->GetMethodID(arrayListClass, "get", "(I)Ljava/lang/Object;") : nullptr;

                                jclass pzArrayListClass = FindClassSafe(env, "zombie/util/list/PZArrayList");
                                jmethodID pzSizeMethod = (pzArrayListClass != nullptr) ? env->GetMethodID(pzArrayListClass, "size", "()I") : nullptr;
                                jmethodID pzGetMethod = (pzArrayListClass != nullptr) ? env->GetMethodID(pzArrayListClass, "get", "(I)Ljava/lang/Object;") : nullptr;

                                jclass isoItemClass = FindClassSafe(env, "zombie/iso/objects/IsoWorldInventoryObject");
                                jmethodID iGetX = (isoItemClass != nullptr) ? env->GetMethodID(isoItemClass, "getX", "()F") : nullptr;
                                jmethodID iGetY = (isoItemClass != nullptr) ? env->GetMethodID(isoItemClass, "getY", "()F") : nullptr;
                                jmethodID iGetZ = (isoItemClass != nullptr) ? env->GetMethodID(isoItemClass, "getZ", "()F") : nullptr;
                                jmethodID iGetItem = (isoItemClass != nullptr) ? env->GetMethodID(isoItemClass, "getItem", "()Lzombie/inventory/InventoryItem;") : nullptr;

                                jclass isoObjectClass = FindClassSafe(env, "zombie/iso/IsoObject");
                                jmethodID getContainerMethod = (isoObjectClass != nullptr) ? env->GetMethodID(isoObjectClass, "getContainer", "()Lzombie/inventory/ItemContainer;") : nullptr;
                                jmethodID objGetX = (isoObjectClass != nullptr) ? env->GetMethodID(isoObjectClass, "getX", "()F") : nullptr;
                                jmethodID objGetY = (isoObjectClass != nullptr) ? env->GetMethodID(isoObjectClass, "getY", "()F") : nullptr;
                                jmethodID objGetZ = (isoObjectClass != nullptr) ? env->GetMethodID(isoObjectClass, "getZ", "()F") : nullptr;

                                jclass itemContainerClass = FindClassSafe(env, "zombie/inventory/ItemContainer");
                                jmethodID getItemsMethod = (itemContainerClass != nullptr) ? env->GetMethodID(itemContainerClass, "getItems", "()Ljava/util/ArrayList;") : nullptr;

                                jclass invItemClass = FindClassSafe(env, "zombie/inventory/InventoryItem");
                                jmethodID invGetName = (invItemClass != nullptr) ? env->GetMethodID(invItemClass, "getName", "()Ljava/lang/String;") : nullptr;
                                jmethodID invGetFullType = (invItemClass != nullptr) ? env->GetMethodID(invItemClass, "getFullType", "()Ljava/lang/String;") : nullptr;
                                jmethodID invGetCategory = (invItemClass != nullptr) ? env->GetMethodID(invItemClass, "getCategory", "()Ljava/lang/String;") : nullptr;
                                jmethodID invGetDisplayCategory = (invItemClass != nullptr) ? env->GetMethodID(invItemClass, "getDisplayCategory", "()Ljava/lang/String;") : nullptr;

                                jclass handWeaponClass = FindClassSafe(env, "zombie/inventory/types/HandWeapon");
                                jmethodID hwIsRanged = (handWeaponClass != nullptr) ? env->GetMethodID(handWeaponClass, "isRanged", "()Z") : nullptr;

                                cachedContainerItems.clear( );

                                int minX = (int)px - 30;
                                int maxX = (int)px + 30;
                                int minY = (int)py - 30;
                                int maxY = (int)py + 30;
                                int z = (int)pz;

                                if (getGridSquareMethod && getWorldObjectsMethod && sizeMethod && getMethod && iGetX) {
                                    for (int x = minX; x <= maxX; x++) {
                                        for (int y = minY; y <= maxY; y++) {
                                            jobject squareObj = env->CallObjectMethod(currentCellObj, getGridSquareMethod, x, y, z);
                                            if (squareObj != nullptr) {
                                                jobject worldObjectsListObj = env->CallObjectMethod(squareObj, getWorldObjectsMethod);
                                                if (worldObjectsListObj != nullptr) {
                                                    jint itemCount = env->CallIntMethod(worldObjectsListObj, sizeMethod);
                                                    for (jint i = 0; i < itemCount; i++) {
                                                        jobject itemObj = env->CallObjectMethod(worldObjectsListObj, getMethod, i);
                                                        if (itemObj != nullptr) {
                                                            if (isoItemClass != nullptr && env->IsInstanceOf(itemObj, isoItemClass)) {
                                                                float ix = env->CallFloatMethod(itemObj, iGetX);
                                                                float iy = env->CallFloatMethod(itemObj, iGetY);
                                                                float iz = env->CallFloatMethod(itemObj, iGetZ);

                                                                TargetEntity ent;
                                                                ent.x = ix;
                                                                ent.y = iy;
                                                                ent.z = iz;
                                                                ent.isZombie = false;
                                                                ent.isPlayer = false;
                                                                ent.isDead = false;
                                                                ent.isItem = true;
                                                                ent.name = "Item";

                                                                if (iGetItem != nullptr && invGetName != nullptr) {
                                                                    jobject invItemObj = env->CallObjectMethod(itemObj, iGetItem);
                                                                    if (invItemObj != nullptr) {
                                                                        jstring nameStr = (jstring)env->CallObjectMethod(invItemObj, invGetName);
                                                                        if (nameStr != nullptr) {
                                                                            const char* cName = env->GetStringUTFChars(nameStr, nullptr);
                                                                            if (cName) {
                                                                                ent.name = cName;
                                                                                env->ReleaseStringUTFChars(nameStr, cName);
                                                                            }
                                                                            env->DeleteLocalRef(nameStr);
                                                                        }
                                                                        if (invGetFullType != nullptr) {
                                                                            jstring ftStr = (jstring)env->CallObjectMethod(invItemObj, invGetFullType);
                                                                            if (ftStr != nullptr) {
                                                                                const char* cFt = env->GetStringUTFChars(ftStr, nullptr);
                                                                                if (cFt) {
                                                                                    ent.fullType = cFt;
                                                                                    env->ReleaseStringUTFChars(ftStr, cFt);
                                                                                }
                                                                                env->DeleteLocalRef(ftStr);
                                                                            }
                                                                        }
                                                                        if (invGetCategory != nullptr) {
                                                                            jstring catStr = (jstring)env->CallObjectMethod(invItemObj, invGetCategory);
                                                                            if (catStr != nullptr) {
                                                                                const char* cCat = env->GetStringUTFChars(catStr, nullptr);
                                                                                if (cCat) {
                                                                                    ent.category = cCat;
                                                                                    env->ReleaseStringUTFChars(catStr, cCat);
                                                                                }
                                                                                env->DeleteLocalRef(catStr);
                                                                            }
                                                                        }
                                                                        if (invGetDisplayCategory != nullptr) {
                                                                            jstring dCatStr = (jstring)env->CallObjectMethod(invItemObj, invGetDisplayCategory);
                                                                            if (dCatStr != nullptr) {
                                                                                const char* cDCat = env->GetStringUTFChars(dCatStr, nullptr);
                                                                                if (cDCat) {
                                                                                    if (std::string(cDCat) == "Ammo")
                                                                                        ent.category = "Ammo";
                                                                                    env->ReleaseStringUTFChars(dCatStr, cDCat);
                                                                                }
                                                                                env->DeleteLocalRef(dCatStr);
                                                                            }
                                                                        }
                                                                        if (ent.category == "Weapon" && handWeaponClass != nullptr && env->IsInstanceOf(invItemObj, handWeaponClass)) {
                                                                            if (hwIsRanged != nullptr) {
                                                                                jboolean isRanged = env->CallBooleanMethod(invItemObj, hwIsRanged);
                                                                                ent.category = isRanged ? "Firearm" : "Melee";
                                                                            } else {
                                                                                ent.category = "Melee";
                                                                            }
                                                                        }
                                                                        env->DeleteLocalRef(invItemObj);
                                                                    }
                                                                }

                                                                if ((ent.category.empty( ) || IsCategoryEnabled(ent.category)) && IsItemWhitelisted(ent.category, ent.fullType, ent.name)) {
                                                                    cachedItems.push_back(ent);
                                                                }
                                                            }
                                                            env->DeleteLocalRef(itemObj);
                                                        }
                                                    }
                                                    env->DeleteLocalRef(worldObjectsListObj);
                                                }

                                                // Container Items scanning
                                                if (getObjectsMethod && pzSizeMethod && pzGetMethod && getContainerMethod && getItemsMethod && objGetX) {
                                                    jobject objectsListObj = env->CallObjectMethod(squareObj, getObjectsMethod);
                                                    if (objectsListObj != nullptr) {
                                                        jint objCount = env->CallIntMethod(objectsListObj, pzSizeMethod);
                                                        for (jint j = 0; j < objCount; j++) {
                                                            jobject obj = env->CallObjectMethod(objectsListObj, pzGetMethod, j);
                                                            if (obj != nullptr) {
                                                                jobject containerObj = env->CallObjectMethod(obj, getContainerMethod);
                                                                if (containerObj != nullptr) {
                                                                    jobject itemsListObj = env->CallObjectMethod(containerObj, getItemsMethod);
                                                                    if (itemsListObj != nullptr) {
                                                                        jint cItemCount = env->CallIntMethod(itemsListObj, sizeMethod);
                                                                        if (cItemCount > 0) {
                                                                            float ix = env->CallFloatMethod(obj, objGetX);
                                                                            float iy = env->CallFloatMethod(obj, objGetY);
                                                                            float iz = env->CallFloatMethod(obj, objGetZ);

                                                                            for (jint k = 0; k < cItemCount; k++) {
                                                                                jobject invItemObj = env->CallObjectMethod(itemsListObj, getMethod, k);
                                                                                if (invItemObj != nullptr) {
                                                                                    ContainerItemData cData;
                                                                                    cData.x = ix;
                                                                                    cData.y = iy;
                                                                                    cData.z = iz;
                                                                                    cData.itemName = "Unknown";
                                                                                    if (invGetName != nullptr) {
                                                                                        jstring nameStr = (jstring)env->CallObjectMethod(invItemObj, invGetName);
                                                                                        if (nameStr != nullptr) {
                                                                                            const char* cName = env->GetStringUTFChars(nameStr, nullptr);
                                                                                            if (cName) {
                                                                                                cData.itemName = cName;
                                                                                                env->ReleaseStringUTFChars(nameStr, cName);
                                                                                            }
                                                                                            env->DeleteLocalRef(nameStr);
                                                                                        }
                                                                                        if (invGetFullType != nullptr) {
                                                                                            jstring ftStr = (jstring)env->CallObjectMethod(invItemObj, invGetFullType);
                                                                                            if (ftStr != nullptr) {
                                                                                                const char* cFt = env->GetStringUTFChars(ftStr, nullptr);
                                                                                                if (cFt) {
                                                                                                    cData.fullType = cFt;
                                                                                                    env->ReleaseStringUTFChars(ftStr, cFt);
                                                                                                }
                                                                                                env->DeleteLocalRef(ftStr);
                                                                                            }
                                                                                        }
                                                                                        if (invGetCategory != nullptr) {
                                                                                            jstring catStr = (jstring)env->CallObjectMethod(invItemObj, invGetCategory);
                                                                                            if (catStr != nullptr) {
                                                                                                const char* cCat = env->GetStringUTFChars(catStr, nullptr);
                                                                                                if (cCat) {
                                                                                                    cData.category = cCat;
                                                                                                    env->ReleaseStringUTFChars(catStr, cCat);
                                                                                                }
                                                                                                env->DeleteLocalRef(catStr);
                                                                                            }
                                                                                        }
                                                                                        if (invGetDisplayCategory != nullptr) {
                                                                                            jstring dCatStr = (jstring)env->CallObjectMethod(invItemObj, invGetDisplayCategory);
                                                                                            if (dCatStr != nullptr) {
                                                                                                const char* cDCat = env->GetStringUTFChars(dCatStr, nullptr);
                                                                                                if (cDCat) {
                                                                                                    if (std::string(cDCat) == "Ammo")
                                                                                                        cData.category = "Ammo";
                                                                                                    env->ReleaseStringUTFChars(dCatStr, cDCat);
                                                                                                }
                                                                                                env->DeleteLocalRef(dCatStr);
                                                                                            }
                                                                                        }
                                                                                        if (cData.category == "Weapon" && handWeaponClass != nullptr && env->IsInstanceOf(invItemObj, handWeaponClass)) {
                                                                                            if (hwIsRanged != nullptr) {
                                                                                                jboolean isRanged = env->CallBooleanMethod(invItemObj, hwIsRanged);
                                                                                                cData.category = isRanged ? "Firearm" : "Melee";
                                                                                            } else {
                                                                                                cData.category = "Melee";
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                    if ((cData.category.empty( ) || IsCategoryEnabled(cData.category)) && IsItemWhitelisted(cData.category, cData.fullType, cData.itemName)) {
                                                                                        cachedContainerItems.push_back(cData);
                                                                                    }
                                                                                    env->DeleteLocalRef(invItemObj);
                                                                                }
                                                                            }
                                                                        }
                                                                        env->DeleteLocalRef(itemsListObj);
                                                                    }
                                                                    env->DeleteLocalRef(containerObj);
                                                                }
                                                                env->DeleteLocalRef(obj);
                                                            }
                                                        }
                                                        env->DeleteLocalRef(objectsListObj);
                                                    }
                                                }

                                                env->DeleteLocalRef(squareObj);
                                            }
                                        }
                                    }
                                }
                                if (invItemClass)
                                    env->DeleteLocalRef(invItemClass);
                                if (handWeaponClass)
                                    env->DeleteLocalRef(handWeaponClass);
                                if (isoItemClass)
                                    env->DeleteLocalRef(isoItemClass);
                                if (arrayListClass)
                                    env->DeleteLocalRef(arrayListClass);
                                if (gridSquareClass)
                                    env->DeleteLocalRef(gridSquareClass);
                                if (pzArrayListClass)
                                    env->DeleteLocalRef(pzArrayListClass);
                                if (isoObjectClass)
                                    env->DeleteLocalRef(isoObjectClass);
                                if (itemContainerClass)
                                    env->DeleteLocalRef(itemContainerClass);
                            }

                            // Add cached items to newEntities, updating distance
                            for (auto& item : cachedItems) {
                                float dx = item.x - px;
                                float dy = item.y - py;
                                item.distance = std::sqrt(dx * dx + dy * dy);
                                if (item.distance <= fESPMaxDistance) {
                                    newEntities.push_back(item);
                                }
                            }

                            for (auto& citem : cachedContainerItems) {
                                float dx = citem.x - px;
                                float dy = citem.y - py;
                                citem.distance = std::sqrt(dx * dx + dy * dy);
                                if (citem.distance <= fESPMaxDistance) {
                                    newContainerItems.push_back(citem);
                                }
                            }
                        }

                        env->DeleteLocalRef(currentCellObj);
                    }
                    if (isoCellClass != nullptr)
                        env->DeleteLocalRef(isoCellClass);
                    env->DeleteLocalRef(isoWorldObj);
                }
            }
            env->DeleteLocalRef(isoWorldClass);
        }

        env->DeleteLocalRef(localPlayerObj);
        env->DeleteLocalRef(isoPlayerClass);

        // Refresco de posiciones de lejanos via VoiceManagerData (SyncRadioData).
        // Lee la lista estatica del sistema de radio/VOIP (indice = onlineId) que el
        // server reenvia a todos, y actualiza g_MapPlayerCache para que el HUD y el
        // mapa M reflejen posiciones en tiempo real (~3s) sin esperar el TTL.
        ApplyRadioPositions(env);

        int zCount = 0;
        int pCount = 0;
        for (const auto& e : newEntities) {
            if (e.isZombie)
                zCount++;
            if (e.isPlayer)
                pCount++;
        }
        g_JNIDebug.zombieCount = zCount;
        g_JNIDebug.playerCount = pCount;

        {
            std::lock_guard<std::mutex> lock(g_DataMutex);
            g_Entities = std::move(newEntities);
            g_ContainerItems = std::move(newContainerItems);
        }
    }

    // Vision 360: fuerza el campo privado IsoGameCharacter.wornItemsVisionModifier
    // a un valor minimo (multiplicador 1.0/modificador ~ 1000) para que el cono de
    // vision siempre se clampee a 360 grados en LightingJNI.calculateVisionCone().
    // El juego solo recalcula ese campo en OnClothingUpdated (cambio de ropa), asi que
    // escribirlo cada frame en el hook de swap es robusto. Al desactivar se restaura
    // el valor real invocando updateWornItemsVisionModifier() una vez.
    void ApplyVision360(JNIEnv* env) {
        if (env == nullptr)
            return;

        static bool s_wasOn = false;

        // Si esta apagado y nunca estuvo encendido: no hacer nada (evita JNI por frame).
        if (!bVision360 && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        // Cachear clases y fieldID como global refs para no buscar cada frame.
        static jclass s_isoPlayerClass = nullptr;
        static jclass s_isoGameCharClass = nullptr;
        static jfieldID s_visionField = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jmethodID s_updateMethod = nullptr;

        if (s_isoPlayerClass == nullptr) {
            jclass localPlayerClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
            if (localPlayerClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_isoPlayerClass = static_cast<jclass>(env->NewGlobalRef(localPlayerClass));
            env->DeleteLocalRef(localPlayerClass);
        }

        if (s_getInstanceMethod == nullptr) {
            s_getInstanceMethod = env->GetStaticMethodID(s_isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
            if (env->ExceptionCheck( ) || s_getInstanceMethod == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
        }

        jobject localPlayerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_getInstanceMethod);
        if (env->ExceptionCheck( ) || localPlayerObj == nullptr) {
            env->ExceptionClear( );
            s_wasOn = false;
            return;
        }

        if (bVision360) {
            if (s_isoGameCharClass == nullptr) {
                jclass localGameCharClass = FindClassSafe(env, "zombie/characters/IsoGameCharacter");
                if (localGameCharClass == nullptr) {
                    env->ExceptionClear( );
                    env->DeleteLocalRef(localPlayerObj);
                    s_wasOn = false;
                    return;
                }
                s_isoGameCharClass = static_cast<jclass>(env->NewGlobalRef(localGameCharClass));
                env->DeleteLocalRef(localGameCharClass);
            }

            if (s_visionField == nullptr) {
                s_visionField = env->GetFieldID(s_isoGameCharClass, "wornItemsVisionModifier", "F");
                if (env->ExceptionCheck( )) {
                    env->ExceptionClear( );
                    s_visionField = nullptr;
                }
            }
            if (s_visionField != nullptr) {
                env->SetFloatField(localPlayerObj, s_visionField, 0.001f);
                env->ExceptionClear( );
            }
            s_wasOn = true;
        } else if (s_wasOn) {
            // Transicion OFF: restaurar el modificador real basado en la ropa equipada.
            if (s_updateMethod == nullptr) {
                s_updateMethod = env->GetMethodID(s_isoPlayerClass, "updateWornItemsVisionModifier", "()V");
                if (env->ExceptionCheck( )) {
                    env->ExceptionClear( );
                    s_updateMethod = nullptr;
                }
            }
            if (s_updateMethod != nullptr) {
                env->CallVoidMethod(localPlayerObj, s_updateMethod);
                env->ExceptionClear( );
            }
            s_wasOn = false;
        }

        env->DeleteLocalRef(localPlayerObj);
    }

    void ApplyAlwaysHit(JNIEnv* env) {
        if (env == nullptr)
            return;

        static bool s_wasOn = false;

        // Si esta apagado y nunca estuvo encendido: no hacer nada (evita JNI por frame).
        if (!bAlwaysHit && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        // Cachear clases y fieldID como global refs para no buscar cada frame.
        // Cadena objetivo: DebugOptions.instance.character.debug.alwaysHitTarget
        // (BooleanDebugOption debugOnly). Al escribir su campo protegido defaultValue
        // (heredado de BooleanConfigOption), getValue() devuelve getDefaultValue() sin
        // tocar Core.debug => no se activa el modo debug ante el servidor (bit 2048).
        static jclass s_debugOptionsClass = nullptr;
        static jclass s_characterClass = nullptr;
        static jclass s_debugOGClass = nullptr;
        static jclass s_booleanDebugOptionClass = nullptr;
        static jfieldID s_instanceField = nullptr;
        static jfieldID s_characterField = nullptr;
        static jfieldID s_debugField = nullptr;
        static jfieldID s_alwaysHitTargetField = nullptr;
        static jfieldID s_defaultValueField = nullptr;

        if (s_debugOptionsClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/debug/DebugOptions");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_debugOptionsClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_instanceField == nullptr) {
            s_instanceField = env->GetStaticFieldID(s_debugOptionsClass, "instance", "Lzombie/debug/DebugOptions;");
            if (env->ExceptionCheck( ) || s_instanceField == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
        }

        jobject instanceObj = env->GetStaticObjectField(s_debugOptionsClass, s_instanceField);
        if (env->ExceptionCheck( ) || instanceObj == nullptr) {
            env->ExceptionClear( );
            s_wasOn = false;
            return;
        }

        if (s_characterField == nullptr) {
            s_characterField = env->GetFieldID(s_debugOptionsClass, "character", "Lzombie/debug/options/Character;");
            if (env->ExceptionCheck( ) || s_characterField == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(instanceObj);
                s_wasOn = false;
                return;
            }
        }

        jobject characterObj = env->GetObjectField(instanceObj, s_characterField);
        if (env->ExceptionCheck( ) || characterObj == nullptr) {
            env->ExceptionClear( );
            env->DeleteLocalRef(instanceObj);
            s_wasOn = false;
            return;
        }

        if (s_characterClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/debug/options/Character");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(instanceObj);
                env->DeleteLocalRef(characterObj);
                s_wasOn = false;
                return;
            }
            s_characterClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_debugOGClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/debug/options/Character$DebugOG");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(instanceObj);
                env->DeleteLocalRef(characterObj);
                s_wasOn = false;
                return;
            }
            s_debugOGClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_debugField == nullptr) {
            s_debugField = env->GetFieldID(s_characterClass, "debug", "Lzombie/debug/options/Character$DebugOG;");
            if (env->ExceptionCheck( ) || s_debugField == nullptr) {
                env->ExceptionClear( );
                s_debugField = nullptr;
            }
        }

        if (s_debugField == nullptr) {
            env->DeleteLocalRef(instanceObj);
            env->DeleteLocalRef(characterObj);
            s_wasOn = false;
            return;
        }

        jobject debugOGObj = env->GetObjectField(characterObj, s_debugField);
        if (env->ExceptionCheck( ) || debugOGObj == nullptr) {
            env->ExceptionClear( );
            env->DeleteLocalRef(instanceObj);
            env->DeleteLocalRef(characterObj);
            s_wasOn = false;
            return;
        }

        if (s_booleanDebugOptionClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/debug/BooleanDebugOption");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(instanceObj);
                env->DeleteLocalRef(characterObj);
                env->DeleteLocalRef(debugOGObj);
                s_wasOn = false;
                return;
            }
            s_booleanDebugOptionClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_alwaysHitTargetField == nullptr) {
            s_alwaysHitTargetField = env->GetFieldID(s_debugOGClass, "alwaysHitTarget", "Lzombie/debug/BooleanDebugOption;");
            if (env->ExceptionCheck( ) || s_alwaysHitTargetField == nullptr) {
                env->ExceptionClear( );
                s_alwaysHitTargetField = nullptr;
            }
        }

        if (s_defaultValueField == nullptr) {
            s_defaultValueField = env->GetFieldID(s_booleanDebugOptionClass, "defaultValue", "Z");
            if (env->ExceptionCheck( ) || s_defaultValueField == nullptr) {
                env->ExceptionClear( );
                s_defaultValueField = nullptr;
            }
        }

        static jmethodID s_getValueMethod = nullptr;
        if (s_getValueMethod == nullptr) {
            s_getValueMethod = env->GetMethodID(s_booleanDebugOptionClass, "getValue", "()Z");
            if (env->ExceptionCheck( ) || s_getValueMethod == nullptr) {
                env->ExceptionClear( );
                s_getValueMethod = nullptr;
            }
        }

        g_JNIDebug.alwaysHitActive = false;
        if (s_alwaysHitTargetField != nullptr && s_defaultValueField != nullptr) {
            jobject alwaysHitTargetObj = env->GetObjectField(debugOGObj, s_alwaysHitTargetField);
            if (!env->ExceptionCheck( ) && alwaysHitTargetObj != nullptr) {
                env->SetBooleanField(alwaysHitTargetObj, s_defaultValueField, bAlwaysHit ? (jboolean)1 : (jboolean)0);
                env->ExceptionClear( );

                // Readback: verificar que getValue() (lo que lee CombatManager) refleja el cambio.
                if (s_getValueMethod != nullptr) {
                    g_JNIDebug.alwaysHitActive = env->CallBooleanMethod(alwaysHitTargetObj, s_getValueMethod) != 0;
                    env->ExceptionClear( );
                }
                env->DeleteLocalRef(alwaysHitTargetObj);
            } else {
                env->ExceptionClear( );
            }
        }

        env->DeleteLocalRef(debugOGObj);
        env->DeleteLocalRef(characterObj);
        env->DeleteLocalRef(instanceObj);

        s_wasOn = bAlwaysHit;
    }

    void ApplyFullBright(JNIEnv* env) {
        if (env == nullptr)
            return;

        static bool s_wasOn = false;

        // Si esta apagado y nunca estuvo encendido: no hacer nada (evita JNI por frame).
        if (!bFullBright && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        // Cadena objetivo: DebugOptions.instance.fboRenderChunk.nolighting
        // (BooleanDebugOption debugOnly, FBORenderDebugOptions.java). Al escribir su
        // campo protegido defaultValue, getValue() devuelve getDefaultValue() sin
        // tocar Core.debug => no se activa el modo debug ante el servidor (bit 2048).
        // Con nolighting=true todas las sprites se renderizan con ColorInfo(1,1,1)
        // (aplicado DESPUES del fade de blackout de habitaciones), iluminando
        // habitaciones cerradas y cuartos no visibles. Indetectable en MP (solo render).
        static jclass s_debugOptionsClass = nullptr;
        static jclass s_fboRenderDebugOptionsClass = nullptr;
        static jclass s_booleanDebugOptionClass = nullptr;
        static jfieldID s_instanceField = nullptr;
        static jfieldID s_fboRenderChunkField = nullptr;
        static jfieldID s_nolightingField = nullptr;
        static jfieldID s_defaultValueField = nullptr;

        if (s_debugOptionsClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/debug/DebugOptions");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_debugOptionsClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_instanceField == nullptr) {
            s_instanceField = env->GetStaticFieldID(s_debugOptionsClass, "instance", "Lzombie/debug/DebugOptions;");
            if (env->ExceptionCheck( ) || s_instanceField == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
        }

        jobject instanceObj = env->GetStaticObjectField(s_debugOptionsClass, s_instanceField);
        if (env->ExceptionCheck( ) || instanceObj == nullptr) {
            env->ExceptionClear( );
            s_wasOn = false;
            return;
        }

        if (s_fboRenderChunkField == nullptr) {
            s_fboRenderChunkField = env->GetFieldID(s_debugOptionsClass, "fboRenderChunk", "Lzombie/iso/fboRenderChunk/FBORenderDebugOptions;");
            if (env->ExceptionCheck( ) || s_fboRenderChunkField == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(instanceObj);
                s_wasOn = false;
                return;
            }
        }

        jobject fboRenderChunkObj = env->GetObjectField(instanceObj, s_fboRenderChunkField);
        if (env->ExceptionCheck( ) || fboRenderChunkObj == nullptr) {
            env->ExceptionClear( );
            env->DeleteLocalRef(instanceObj);
            s_wasOn = false;
            return;
        }

        if (s_fboRenderDebugOptionsClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/iso/fboRenderChunk/FBORenderDebugOptions");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(instanceObj);
                env->DeleteLocalRef(fboRenderChunkObj);
                s_wasOn = false;
                return;
            }
            s_fboRenderDebugOptionsClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_nolightingField == nullptr) {
            s_nolightingField = env->GetFieldID(s_fboRenderDebugOptionsClass, "nolighting", "Lzombie/debug/BooleanDebugOption;");
            if (env->ExceptionCheck( ) || s_nolightingField == nullptr) {
                env->ExceptionClear( );
                s_nolightingField = nullptr;
            }
        }

        if (s_booleanDebugOptionClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/debug/BooleanDebugOption");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(instanceObj);
                env->DeleteLocalRef(fboRenderChunkObj);
                s_wasOn = false;
                return;
            }
            s_booleanDebugOptionClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_defaultValueField == nullptr) {
            s_defaultValueField = env->GetFieldID(s_booleanDebugOptionClass, "defaultValue", "Z");
            if (env->ExceptionCheck( ) || s_defaultValueField == nullptr) {
                env->ExceptionClear( );
                s_defaultValueField = nullptr;
            }
        }

        static jmethodID s_getValueMethod = nullptr;
        if (s_getValueMethod == nullptr) {
            s_getValueMethod = env->GetMethodID(s_booleanDebugOptionClass, "getValue", "()Z");
            if (env->ExceptionCheck( ) || s_getValueMethod == nullptr) {
                env->ExceptionClear( );
                s_getValueMethod = nullptr;
            }
        }

        g_JNIDebug.fullBrightActive = false;
        if (s_nolightingField != nullptr && s_defaultValueField != nullptr) {
            jobject nolightingObj = env->GetObjectField(fboRenderChunkObj, s_nolightingField);
            if (!env->ExceptionCheck( ) && nolightingObj != nullptr) {
                env->SetBooleanField(nolightingObj, s_defaultValueField, bFullBright ? (jboolean)1 : (jboolean)0);
                env->ExceptionClear( );

                // Readback: verificar que getValue() (lo que lee el render) refleja el cambio.
                if (s_getValueMethod != nullptr) {
                    g_JNIDebug.fullBrightActive = env->CallBooleanMethod(nolightingObj, s_getValueMethod) != 0;
                    env->ExceptionClear( );
                }
                env->DeleteLocalRef(nolightingObj);
            } else {
                env->ExceptionClear( );
            }
        }

        env->DeleteLocalRef(fboRenderChunkObj);
        env->DeleteLocalRef(instanceObj);

        s_wasOn = bFullBright;
    }

    // Show All On Map: inyecta TODOS los jugadores conectados (fuente IDToPlayerMap,
    // sin censura de faccion ni limite de distancia) en WorldMapRemotePlayers.instance
    // y fuerza mapRemotePlayerVisibility a ALL (4). Asi el mapa vanilla (tecla M,
    // UIWorldMap.renderRemotePlayers) los dibuja con su proyeccion/render nativo.
    // 100% client-side (posiciones ya presentes en IDToPlayerMap, escrituras en listas
    // y opciones locales) => cero paquetes, sin Core.debug, indetectable en MP.
    void ApplyWorldMapAllPlayers(JNIEnv* env) {
        if (env == nullptr)
            return;

        static bool s_wasOn = false;

        // Si esta apagado y nunca estuvo encendido: no hacer nada (evita JNI por frame).
        if (!bShowAllOnMap && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        // Cache de refs globales (una sola vez).
        static jclass s_worldMapRemotePlayersClass = nullptr;
        static jclass s_worldMapRemotePlayerClass = nullptr;
        static jclass s_serverOptionsClass = nullptr;
        static jclass s_integerConfigOptionClass = nullptr;
        static jfieldID s_instanceField = nullptr;
        static jfieldID s_mapRemotePlayerVisibilityField = nullptr;
        static jmethodID s_serverOptionsGetInstanceMethod = nullptr;
        static jmethodID s_getOrCreatePlayerByIDMethod = nullptr;
        static jmethodID s_setFullDataMethod = nullptr;
        static jmethodID s_hasFullDataMethod = nullptr;
        static jmethodID s_setPositionMethod = nullptr;
        static jmethodID s_removePlayerByIDMethod = nullptr;
        static jmethodID s_setValueMethod = nullptr;
        static jmethodID s_getValueMethod = nullptr;
        static std::vector<short> s_injectedIDs;
        static int s_originalVisibility = 1;
        static bool s_originalCaptured = false;

        // Resolver clase WorldMapRemotePlayers.
        if (s_worldMapRemotePlayersClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/worldMap/WorldMapRemotePlayers");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_worldMapRemotePlayersClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_instanceField == nullptr) {
            s_instanceField = env->GetStaticFieldID(s_worldMapRemotePlayersClass, "instance", "Lzombie/worldMap/WorldMapRemotePlayers;");
            if (env->ExceptionCheck( ) || s_instanceField == nullptr) {
                env->ExceptionClear( );
                s_instanceField = nullptr;
                s_wasOn = false;
                return;
            }
        }

        if (s_getOrCreatePlayerByIDMethod == nullptr) {
            s_getOrCreatePlayerByIDMethod = env->GetMethodID(s_worldMapRemotePlayersClass, "getOrCreatePlayerByID", "(S)Lzombie/worldMap/WorldMapRemotePlayer;");
            if (env->ExceptionCheck( ) || s_getOrCreatePlayerByIDMethod == nullptr) {
                env->ExceptionClear( );
                s_getOrCreatePlayerByIDMethod = nullptr;
                s_wasOn = false;
                return;
            }
        }

        if (s_removePlayerByIDMethod == nullptr) {
            s_removePlayerByIDMethod = env->GetMethodID(s_worldMapRemotePlayersClass, "removePlayerByID", "(S)V");
            if (env->ExceptionCheck( ) || s_removePlayerByIDMethod == nullptr) {
                env->ExceptionClear( );
                s_removePlayerByIDMethod = nullptr;
            }
        }

        if (s_worldMapRemotePlayerClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/worldMap/WorldMapRemotePlayer");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_worldMapRemotePlayerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_setFullDataMethod == nullptr) {
            s_setFullDataMethod = env->GetMethodID(s_worldMapRemotePlayerClass, "setFullData", "(SLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;IFFZZZ)V");
            if (env->ExceptionCheck( ) || s_setFullDataMethod == nullptr) {
                env->ExceptionClear( );
                s_setFullDataMethod = nullptr;
                s_wasOn = false;
                return;
            }
        }

        if (s_hasFullDataMethod == nullptr) {
            s_hasFullDataMethod = env->GetMethodID(s_worldMapRemotePlayerClass, "hasFullData", "()Z");
            if (env->ExceptionCheck( ) || s_hasFullDataMethod == nullptr) {
                env->ExceptionClear( );
                s_hasFullDataMethod = nullptr;
            }
        }

        if (s_setPositionMethod == nullptr) {
            s_setPositionMethod = env->GetMethodID(s_worldMapRemotePlayerClass, "setPosition", "(FF)V");
            if (env->ExceptionCheck( ) || s_setPositionMethod == nullptr) {
                env->ExceptionClear( );
                s_setPositionMethod = nullptr;
            }
        }

        // Resolver cadena ServerOptions.instance.mapRemotePlayerVisibility + setValue/getValue.
        if (s_serverOptionsClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/network/ServerOptions");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_serverOptionsClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_serverOptionsGetInstanceMethod == nullptr) {
            s_serverOptionsGetInstanceMethod = env->GetStaticMethodID(s_serverOptionsClass, "getInstance", "()Lzombie/network/ServerOptions;");
            if (env->ExceptionCheck( ) || s_serverOptionsGetInstanceMethod == nullptr) {
                env->ExceptionClear( );
                s_serverOptionsGetInstanceMethod = nullptr;
                s_wasOn = false;
                return;
            }
        }

        if (s_mapRemotePlayerVisibilityField == nullptr) {
            s_mapRemotePlayerVisibilityField = env->GetFieldID(s_serverOptionsClass, "mapRemotePlayerVisibility", "Lzombie/network/ServerOptions$IntegerServerOption;");
            if (env->ExceptionCheck( ) || s_mapRemotePlayerVisibilityField == nullptr) {
                env->ExceptionClear( );
                s_mapRemotePlayerVisibilityField = nullptr;
                s_wasOn = false;
                return;
            }
        }

        if (s_integerConfigOptionClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/config/IntegerConfigOption");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_integerConfigOptionClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_setValueMethod == nullptr) {
            s_setValueMethod = env->GetMethodID(s_integerConfigOptionClass, "setValue", "(I)V");
            if (env->ExceptionCheck( ) || s_setValueMethod == nullptr) {
                env->ExceptionClear( );
                s_setValueMethod = nullptr;
            }
        }

        if (s_getValueMethod == nullptr) {
            s_getValueMethod = env->GetMethodID(s_integerConfigOptionClass, "getValue", "()I");
            if (env->ExceptionCheck( ) || s_getValueMethod == nullptr) {
                env->ExceptionClear( );
                s_getValueMethod = nullptr;
            }
        }

        jobject instanceObj = env->GetStaticObjectField(s_worldMapRemotePlayersClass, s_instanceField);
        if (env->ExceptionCheck( ) || instanceObj == nullptr) {
            env->ExceptionClear( );
            s_wasOn = false;
            return;
        }

        if (bShowAllOnMap) {
            // Forzar ALL (4) cada frame en la copia cliente de la opcion (el server
            // usa la suya; cambiar la copia local solo afloja el filtro de render).
            jobject serverOptionsObj = env->CallStaticObjectMethod(s_serverOptionsClass, s_serverOptionsGetInstanceMethod);
            if (!env->ExceptionCheck( ) && serverOptionsObj != nullptr) {
                jobject visibilityOptionObj = env->GetObjectField(serverOptionsObj, s_mapRemotePlayerVisibilityField);
                if (!env->ExceptionCheck( ) && visibilityOptionObj != nullptr) {
                    if (!s_originalCaptured && s_getValueMethod != nullptr) {
                        s_originalVisibility = env->CallIntMethod(visibilityOptionObj, s_getValueMethod);
                        env->ExceptionClear( );
                        s_originalCaptured = true;
                    }
                    if (s_setValueMethod != nullptr) {
                        env->CallVoidMethod(visibilityOptionObj, s_setValueMethod, 4);
                        env->ExceptionClear( );
                    }
                    env->DeleteLocalRef(visibilityOptionObj);
                } else {
                    env->ExceptionClear( );
                }
                env->DeleteLocalRef(serverOptionsObj);
            } else {
                env->ExceptionClear( );
            }

            // Snapshot del cache de ultima posicion conocida (todos los conectados,
            // sin filtro, sobrevive a la purga de 5s del juego) bajo mutex.
            std::vector<WorldMapPlayerData> mapPlayersCopy;
            {
                std::lock_guard<std::mutex> lock(g_DataMutex);
                mapPlayersCopy.reserve(g_MapPlayerCache.size( ));
                for (const auto& kv : g_MapPlayerCache) {
                    const auto& e = kv.second;
                    WorldMapPlayerData mp;
                    mp.name = e.name;
                    mp.x = e.x;
                    mp.y = e.y;
                    mp.onlineID = e.onlineID;
                    mp.invisible = e.invisible;
                    mp.disguised = e.disguised;
                    mapPlayersCopy.push_back(mp);
                }
            }

            // Inyectar/actualizar cada jugador.
            std::vector<short> currentIDs;
            currentIDs.reserve(mapPlayersCopy.size( ));
            for (const auto& mp : mapPlayersCopy) {
                if (mp.onlineID == 0)
                    continue;
                currentIDs.push_back(mp.onlineID);

                jobject remotePlayerObj = env->CallObjectMethod(instanceObj, s_getOrCreatePlayerByIDMethod, mp.onlineID);
                if (env->ExceptionCheck( ) || remotePlayerObj == nullptr) {
                    env->ExceptionClear( );
                    continue;
                }

                bool hasFullData = (s_hasFullDataMethod != nullptr) && env->CallBooleanMethod(remotePlayerObj, s_hasFullDataMethod) != 0;
                env->ExceptionClear( );

                if (!hasFullData && s_setFullDataMethod != nullptr) {
                    jstring nameJStr = env->NewStringUTF(mp.name.empty( ) ? "?" : mp.name.c_str( ));
                    jstring emptyJStr = env->NewStringUTF("");
                    if (nameJStr != nullptr && emptyJStr != nullptr) {
                        env->CallVoidMethod(
                            remotePlayerObj, s_setFullDataMethod,
                            (jshort)0, nameJStr, emptyJStr, emptyJStr, emptyJStr, (jint)0,
                            mp.x, mp.y, (jboolean)0, (jboolean)(mp.disguised ? 1 : 0), (jboolean)1);
                        env->ExceptionClear( );
                    } else {
                        env->ExceptionClear( );
                    }
                    env->DeleteLocalRef(nameJStr);
                    env->DeleteLocalRef(emptyJStr);
                } else if (s_setPositionMethod != nullptr) {
                    // Ya tiene datos completos: solo refrescar la posicion.
                    env->CallVoidMethod(remotePlayerObj, s_setPositionMethod, mp.x, mp.y);
                    env->ExceptionClear( );
                }

                env->DeleteLocalRef(remotePlayerObj);
            }

            // Limpiar jugadores que ya no estan conectados (desconexion) y que
            // nosotros inyectamos (los de faccion los limpia el propio juego).
            for (size_t i = 0; i < s_injectedIDs.size( ); ) {
                short id = s_injectedIDs[i];
                bool stillPresent = false;
                for (short cid : currentIDs) {
                    if (cid == id) {
                        stillPresent = true;
                        break;
                    }
                }
                if (!stillPresent && s_removePlayerByIDMethod != nullptr) {
                    env->CallVoidMethod(instanceObj, s_removePlayerByIDMethod, id);
                    env->ExceptionClear( );
                    s_injectedIDs.erase(s_injectedIDs.begin( ) + i);
                } else {
                    ++i;
                }
            }
            for (short cid : currentIDs) {
                bool alreadyTracked = false;
                for (short id : s_injectedIDs) {
                    if (id == cid) {
                        alreadyTracked = true;
                        break;
                    }
                }
                if (!alreadyTracked)
                    s_injectedIDs.push_back(cid);
            }

            s_wasOn = true;
        } else if (s_wasOn) {
            // Transicion OFF: remover todos los jugadores que inyectamos y restaurar
            // el valor original de mapRemotePlayerVisibility (para no dejar el mapa
            // "aflojado" tras apagar el cheat).
            for (short id : s_injectedIDs) {
                if (s_removePlayerByIDMethod != nullptr) {
                    env->CallVoidMethod(instanceObj, s_removePlayerByIDMethod, id);
                    env->ExceptionClear( );
                }
            }
            s_injectedIDs.clear( );

            if (s_originalCaptured && s_setValueMethod != nullptr) {
                jobject serverOptionsObj = env->CallStaticObjectMethod(s_serverOptionsClass, s_serverOptionsGetInstanceMethod);
                if (!env->ExceptionCheck( ) && serverOptionsObj != nullptr) {
                    jobject visibilityOptionObj = env->GetObjectField(serverOptionsObj, s_mapRemotePlayerVisibilityField);
                    if (!env->ExceptionCheck( ) && visibilityOptionObj != nullptr) {
                        env->CallVoidMethod(visibilityOptionObj, s_setValueMethod, s_originalVisibility);
                        env->ExceptionClear( );
                        env->DeleteLocalRef(visibilityOptionObj);
                    } else {
                        env->ExceptionClear( );
                    }
                    env->DeleteLocalRef(serverOptionsObj);
                } else {
                    env->ExceptionClear( );
                }
                s_originalCaptured = false;
            }

            s_wasOn = false;
        }

        env->DeleteLocalRef(instanceObj);
    }

    // Forza las capas de render del mapa vanilla (tecla M, UIWorldMap.renderer) para
    // que los jugadores inyectados en WorldMapRemotePlayers se dibujen. El juego
    // deja Players/RemotePlayers/PlayerNames en false por defecto y el server ajeno
    // no las activa, asi que sin esto renderRemotePlayers() nunca los pinta.
    // Se localiza el UIWorldMap activo iterando UIManager.getUI() (el mapa M se crea
    // desde Lua y se agrega a esa lista) y via MainScreenState.instance.worldMap
    // (fallback). En la transicion OFF se restauran las capas a false.
    void ApplyWorldMapLayers(JNIEnv* env) {
        if (env == nullptr)
            return;

        static bool s_wasOn = false;

        // Si esta apagado y nunca estuvo encendido: no hacer nada (evita JNI por frame).
        if (!bShowAllOnMap && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        // Cache de refs globales (una sola vez).
        static jclass s_uiManagerClass = nullptr;
        static jclass s_uiWorldMapClass = nullptr;
        static jclass s_uiWorldMapV1Class = nullptr;
        static jclass s_mainScreenStateClass = nullptr;
        static jmethodID s_uiManagerGetUIMethod = nullptr;
        static jmethodID s_uiWorldMapGetAPIv1Method = nullptr;
        static jmethodID s_uiWorldMapV1SetBooleanMethod = nullptr;
        static jmethodID s_uiListSizeMethod = nullptr;
        static jmethodID s_uiListGetMethod = nullptr;
        static jfieldID s_mainScreenStateInstanceField = nullptr;
        static jfieldID s_mainScreenStateWorldMapField = nullptr;

        if (s_uiManagerClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/ui/UIManager");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_uiManagerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_uiManagerGetUIMethod == nullptr) {
            s_uiManagerGetUIMethod = env->GetStaticMethodID(s_uiManagerClass, "getUI", "()Ljava/util/ArrayList;");
            if (env->ExceptionCheck( ) || s_uiManagerGetUIMethod == nullptr) {
                env->ExceptionClear( );
                s_uiManagerGetUIMethod = nullptr;
                s_wasOn = false;
                return;
            }
        }

        if (s_uiWorldMapClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/worldMap/UIWorldMap");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_uiWorldMapClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_uiWorldMapGetAPIv1Method == nullptr) {
            s_uiWorldMapGetAPIv1Method = env->GetMethodID(s_uiWorldMapClass, "getAPIv1", "()Lzombie/worldMap/UIWorldMapV1;");
            if (env->ExceptionCheck( ) || s_uiWorldMapGetAPIv1Method == nullptr) {
                env->ExceptionClear( );
                s_uiWorldMapGetAPIv1Method = nullptr;
                s_wasOn = false;
                return;
            }
        }

        if (s_uiWorldMapV1Class == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/worldMap/UIWorldMapV1");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_uiWorldMapV1Class = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_uiWorldMapV1SetBooleanMethod == nullptr) {
            s_uiWorldMapV1SetBooleanMethod = env->GetMethodID(s_uiWorldMapV1Class, "setBoolean", "(Ljava/lang/String;Z)V");
            if (env->ExceptionCheck( ) || s_uiWorldMapV1SetBooleanMethod == nullptr) {
                env->ExceptionClear( );
                s_uiWorldMapV1SetBooleanMethod = nullptr;
                s_wasOn = false;
                return;
            }
        }

        // Para iterar UIManager.getUI() (ArrayList<UIElementInterface>).
        if (s_uiListSizeMethod == nullptr) {
            jclass listClass = FindClassSafe(env, "java/util/ArrayList");
            if (listClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_uiListSizeMethod = env->GetMethodID(listClass, "size", "()I");
            s_uiListGetMethod = env->GetMethodID(listClass, "get", "(I)Ljava/lang/Object;");
            if (env->ExceptionCheck( ) || s_uiListSizeMethod == nullptr || s_uiListGetMethod == nullptr) {
                env->ExceptionClear( );
                s_uiListSizeMethod = nullptr;
                s_uiListGetMethod = nullptr;
                env->DeleteLocalRef(listClass);
                s_wasOn = false;
                return;
            }
            env->DeleteLocalRef(listClass);
        }

        if (s_mainScreenStateClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/gameStates/MainScreenState");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_mainScreenStateClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_mainScreenStateInstanceField == nullptr) {
            s_mainScreenStateInstanceField = env->GetStaticFieldID(s_mainScreenStateClass, "instance", "Lzombie/gameStates/MainScreenState;");
            if (env->ExceptionCheck( ) || s_mainScreenStateInstanceField == nullptr) {
                env->ExceptionClear( );
                s_mainScreenStateInstanceField = nullptr;
                s_wasOn = false;
                return;
            }
        }

        if (s_mainScreenStateWorldMapField == nullptr) {
            s_mainScreenStateWorldMapField = env->GetFieldID(s_mainScreenStateClass, "worldMap", "Lzombie/worldMap/UIWorldMap;");
            if (env->ExceptionCheck( ) || s_mainScreenStateWorldMapField == nullptr) {
                env->ExceptionClear( );
                s_mainScreenStateWorldMapField = nullptr;
                s_wasOn = false;
                return;
            }
        }

        jboolean want = bShowAllOnMap ? (jboolean)1 : (jboolean)0;

        auto setLayerOnWorldMap = [&](jobject uiWorldMapObj) {
            if (uiWorldMapObj == nullptr || s_uiWorldMapGetAPIv1Method == nullptr || s_uiWorldMapV1SetBooleanMethod == nullptr)
                return;
            jobject apiV1Obj = env->CallObjectMethod(uiWorldMapObj, s_uiWorldMapGetAPIv1Method);
            if (env->ExceptionCheck( ) || apiV1Obj == nullptr) {
                env->ExceptionClear( );
                return;
            }
            const char* layers[] = {"Players", "RemotePlayers", "PlayerNames"};
            for (const char* layer : layers) {
                jstring layerJStr = env->NewStringUTF(layer);
                if (layerJStr != nullptr) {
                    env->CallVoidMethod(apiV1Obj, s_uiWorldMapV1SetBooleanMethod, layerJStr, want);
                    env->ExceptionClear( );
                    env->DeleteLocalRef(layerJStr);
                }
            }
            env->DeleteLocalRef(apiV1Obj);
        };

        // 1) Iterar UIManager.getUI() buscando instancias UIWorldMap activas.
        jobject uiListObj = env->CallStaticObjectMethod(s_uiManagerClass, s_uiManagerGetUIMethod);
        if (!env->ExceptionCheck( ) && uiListObj != nullptr) {
            jint uiCount = env->CallIntMethod(uiListObj, s_uiListSizeMethod);
            env->ExceptionClear( );
            for (jint i = 0; i < uiCount; ++i) {
                jobject elemObj = env->CallObjectMethod(uiListObj, s_uiListGetMethod, i);
                if (env->ExceptionCheck( ) || elemObj == nullptr) {
                    env->ExceptionClear( );
                    continue;
                }
                if (env->IsInstanceOf(elemObj, s_uiWorldMapClass)) {
                    setLayerOnWorldMap(elemObj);
                }
                env->DeleteLocalRef(elemObj);
            }
            env->DeleteLocalRef(uiListObj);
        } else {
            env->ExceptionClear( );
        }

        // 2) Fallback: MainScreenState.instance.worldMap (asignado desde Lua).
        jobject mainStateObj = env->GetStaticObjectField(s_mainScreenStateClass, s_mainScreenStateInstanceField);
        if (!env->ExceptionCheck( ) && mainStateObj != nullptr) {
            jobject worldMapObj = env->GetObjectField(mainStateObj, s_mainScreenStateWorldMapField);
            if (!env->ExceptionCheck( ) && worldMapObj != nullptr) {
                setLayerOnWorldMap(worldMapObj);
                env->DeleteLocalRef(worldMapObj);
            } else {
                env->ExceptionClear( );
            }
            env->DeleteLocalRef(mainStateObj);
        } else {
            env->ExceptionClear( );
        }

        s_wasOn = bShowAllOnMap;
    }

    // Safe Teleport (v0.3.22, Fase 5): teletransporte smooth al clic en el mapa M.
    // El jugador elige un destino en UIWorldMap (tecla M) con un clic izquierdo corto
    // (sin arrastre, <6px) y se mueve gradualmente (~fTeleportSpeed tiles/s) hacia esa
    // celda. El propio IsoPlayer.update() -> sendPlayer2 (IsoPlayer.java:2106) envia un
    // PlayerUpdateReliable por frame al cambiar de tile, asi que el server ve un
    // movimiento rapido legitimo (velocidad <= 20 t/s del AntiCheatSpeed => no kickea).
    // Terrain check por paso: si el tile destino es null / isSolid() o hay pared/
    // ventana/puerta/stairs bloqueante (isBlockedTo) => se aborta (solo terreno
    // transitable, mismo criterio que AntiCheatNoClip.checkPathClamp). No toca
    // Core.debug ni forja paquetes => indetectable en MP.
    void ApplyWorldMapTeleport(JNIEnv* env) {
        if (env == nullptr)
            return;

        // Early-exit: sin armar y sin teleport en curso no hay nada que hacer (0 JNI).
        if (!bTeleportArm && !bTeleportPending)
            return;

        JNILocalFrameGuard frameGuard(env);

        // Cache de refs globales (una sola vez).
        static jclass s_uiManagerClass = nullptr;
        static jclass s_uiWorldMapClass = nullptr;
        static jclass s_uiWorldMapV1Class = nullptr;
        static jclass s_mouseClass = nullptr;
        static jclass s_isoPlayerClass = nullptr;
        static jclass s_isoWorldClass = nullptr;
        static jclass s_isoCellClass = nullptr;
        static jclass s_isoGridSquareClass = nullptr;
        static jmethodID s_uiManagerGetUIMethod = nullptr;
        static jmethodID s_uiListSizeMethod = nullptr;
        static jmethodID s_uiListGetMethod = nullptr;
        static jmethodID s_uiWorldMapGetAPIv1Method = nullptr;
        static jmethodID s_uiWorldMapV1MouseToWorldXMethod = nullptr;
        static jmethodID s_uiWorldMapV1MouseToWorldYMethod = nullptr;
        static jfieldID s_uiWorldMapVisibleField = nullptr;
        static jmethodID s_mouseGetXAMethod = nullptr;
        static jmethodID s_mouseGetYAMethod = nullptr;
        static jmethodID s_mouseIsButtonDownMethod = nullptr;
        static jmethodID s_isoPlayerGetInstanceMethod = nullptr;
        static jmethodID s_isoPlayerGetXMethod = nullptr;
        static jmethodID s_isoPlayerGetYMethod = nullptr;
        static jmethodID s_isoPlayerGetZMethod = nullptr;
        static jmethodID s_isoPlayerSetXMethod = nullptr;
        static jmethodID s_isoPlayerSetYMethod = nullptr;
        static jmethodID s_isoPlayerSetLastXMethod = nullptr;
        static jmethodID s_isoPlayerSetLastYMethod = nullptr;
        static jmethodID s_isoPlayerEnsureNotInVehicleMethod = nullptr;
        static jfieldID s_isoWorldInstanceField = nullptr;
        static jmethodID s_isoWorldGetCellMethod = nullptr;
        static jmethodID s_isoCellGetGridSquareMethod = nullptr;
        static jmethodID s_isoGridSquareIsSolidMethod = nullptr;
        static jmethodID s_isoGridSquareIsBlockedToMethod = nullptr;
        // Clic en el mundo visible (Shift+clic izq.): UIManager.getTileFromMouse + GameKeyboard + Vector2.
        static jclass s_uiManagerClass2 = nullptr;
        static jmethodID s_uiManagerGetTileFromMouseMethod = nullptr;
        static jclass s_gameKeyboardClass = nullptr;
        static jmethodID s_gameKeyboardIsKeyDownMethod = nullptr;
        static jclass s_vector2Class = nullptr;
        static jfieldID s_vector2XField = nullptr;
        static jfieldID s_vector2YField = nullptr;
        static jmethodID s_mouseGetXMethod = nullptr;
        static jmethodID s_mouseGetYMethod = nullptr;

        // Estado de deteccion de clic (press/release de boton izquierdo).
        static bool s_leftWasDown = false;
        static float s_pressX = 0.0f;
        static float s_pressY = 0.0f;
        // Estado de deteccion de clic en el mundo (Shift+clic izq.).
        static bool s_worldLeftWasDown = false;
        static float s_worldPressX = 0.0f;
        static float s_worldPressY = 0.0f;
        // Timing del movimiento suave.
        static std::chrono::steady_clock::time_point s_lastMoveTime = std::chrono::steady_clock::now( );

        auto resolve = [&](bool& failed) {
            auto ensure = [&](bool ok) {
                if (!ok) {
                    env->ExceptionClear( );
                    failed = true;
                }
                return ok;
            };
            if (!failed && s_uiManagerClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/ui/UIManager");
                if (ensure(localClass != nullptr))
                    s_uiManagerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            }
            if (!failed && s_uiManagerGetUIMethod == nullptr)
                ensure((s_uiManagerGetUIMethod = env->GetStaticMethodID(s_uiManagerClass, "getUI", "()Ljava/util/ArrayList;")) != nullptr);
            if (!failed && s_uiWorldMapClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/worldMap/UIWorldMap");
                if (ensure(localClass != nullptr))
                    s_uiWorldMapClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            }
            if (!failed && s_uiWorldMapVisibleField == nullptr)
                ensure((s_uiWorldMapVisibleField = env->GetFieldID(s_uiWorldMapClass, "visible", "Z")) != nullptr);
            if (!failed && s_uiWorldMapGetAPIv1Method == nullptr)
                ensure((s_uiWorldMapGetAPIv1Method = env->GetMethodID(s_uiWorldMapClass, "getAPIv1", "()Lzombie/worldMap/UIWorldMapV1;")) != nullptr);
            if (!failed && s_uiWorldMapV1Class == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/worldMap/UIWorldMapV1");
                if (ensure(localClass != nullptr))
                    s_uiWorldMapV1Class = static_cast<jclass>(env->NewGlobalRef(localClass));
            }
            if (!failed && s_uiWorldMapV1MouseToWorldXMethod == nullptr)
                ensure((s_uiWorldMapV1MouseToWorldXMethod = env->GetMethodID(s_uiWorldMapV1Class, "mouseToWorldX", "()F")) != nullptr);
            if (!failed && s_uiWorldMapV1MouseToWorldYMethod == nullptr)
                ensure((s_uiWorldMapV1MouseToWorldYMethod = env->GetMethodID(s_uiWorldMapV1Class, "mouseToWorldY", "()F")) != nullptr);
            if (!failed && s_mouseClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/input/Mouse");
                if (ensure(localClass != nullptr))
                    s_mouseClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            }
            if (!failed && s_mouseGetXAMethod == nullptr)
                ensure((s_mouseGetXAMethod = env->GetStaticMethodID(s_mouseClass, "getXA", "()I")) != nullptr);
            if (!failed && s_mouseGetYAMethod == nullptr)
                ensure((s_mouseGetYAMethod = env->GetStaticMethodID(s_mouseClass, "getYA", "()I")) != nullptr);
            if (!failed && s_mouseGetXMethod == nullptr)
                ensure((s_mouseGetXMethod = env->GetStaticMethodID(s_mouseClass, "getX", "()I")) != nullptr);
            if (!failed && s_mouseGetYMethod == nullptr)
                ensure((s_mouseGetYMethod = env->GetStaticMethodID(s_mouseClass, "getY", "()I")) != nullptr);
            if (!failed && s_mouseIsButtonDownMethod == nullptr)
                ensure((s_mouseIsButtonDownMethod = env->GetStaticMethodID(s_mouseClass, "isButtonDown", "(I)Z")) != nullptr);
            if (!failed && s_uiListSizeMethod == nullptr) {
                jclass listClass = FindClassSafe(env, "java/util/ArrayList");
                if (ensure(listClass != nullptr)) {
                    s_uiListSizeMethod = env->GetMethodID(listClass, "size", "()I");
                    s_uiListGetMethod = env->GetMethodID(listClass, "get", "(I)Ljava/lang/Object;");
                    ensure(s_uiListSizeMethod != nullptr && s_uiListGetMethod != nullptr);
                    env->DeleteLocalRef(listClass);
                }
            }
            if (!failed && s_isoPlayerClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
                if (ensure(localClass != nullptr))
                    s_isoPlayerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            }
            if (!failed && s_isoPlayerGetInstanceMethod == nullptr)
                ensure((s_isoPlayerGetInstanceMethod = env->GetStaticMethodID(s_isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;")) != nullptr);
            if (!failed && s_isoPlayerGetXMethod == nullptr)
                ensure((s_isoPlayerGetXMethod = env->GetMethodID(s_isoPlayerClass, "getX", "()F")) != nullptr);
            if (!failed && s_isoPlayerGetYMethod == nullptr)
                ensure((s_isoPlayerGetYMethod = env->GetMethodID(s_isoPlayerClass, "getY", "()F")) != nullptr);
            if (!failed && s_isoPlayerGetZMethod == nullptr)
                ensure((s_isoPlayerGetZMethod = env->GetMethodID(s_isoPlayerClass, "getZ", "()F")) != nullptr);
            if (!failed && s_isoPlayerSetXMethod == nullptr)
                ensure((s_isoPlayerSetXMethod = env->GetMethodID(s_isoPlayerClass, "setX", "(F)F")) != nullptr);
            if (!failed && s_isoPlayerSetYMethod == nullptr)
                ensure((s_isoPlayerSetYMethod = env->GetMethodID(s_isoPlayerClass, "setY", "(F)F")) != nullptr);
            if (!failed && s_isoPlayerSetLastXMethod == nullptr)
                ensure((s_isoPlayerSetLastXMethod = env->GetMethodID(s_isoPlayerClass, "setLastX", "(F)F")) != nullptr);
            if (!failed && s_isoPlayerSetLastYMethod == nullptr)
                ensure((s_isoPlayerSetLastYMethod = env->GetMethodID(s_isoPlayerClass, "setLastY", "(F)F")) != nullptr);
            if (!failed && s_isoPlayerEnsureNotInVehicleMethod == nullptr)
                ensure((s_isoPlayerEnsureNotInVehicleMethod = env->GetMethodID(s_isoPlayerClass, "ensureNotInVehicle", "()V")) != nullptr);
            if (!failed && s_isoWorldClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/iso/IsoWorld");
                if (ensure(localClass != nullptr))
                    s_isoWorldClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            }
            if (!failed && s_isoWorldInstanceField == nullptr)
                ensure((s_isoWorldInstanceField = env->GetStaticFieldID(s_isoWorldClass, "instance", "Lzombie/iso/IsoWorld;")) != nullptr);
            if (!failed && s_isoWorldGetCellMethod == nullptr)
                ensure((s_isoWorldGetCellMethod = env->GetMethodID(s_isoWorldClass, "getCell", "()Lzombie/iso/IsoCell;")) != nullptr);
            if (!failed && s_isoCellClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/iso/IsoCell");
                if (ensure(localClass != nullptr))
                    s_isoCellClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            }
            if (!failed && s_isoCellGetGridSquareMethod == nullptr)
                ensure((s_isoCellGetGridSquareMethod = env->GetMethodID(s_isoCellClass, "getGridSquare", "(III)Lzombie/iso/IsoGridSquare;")) != nullptr);
            if (!failed && s_isoGridSquareClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/iso/IsoGridSquare");
                if (ensure(localClass != nullptr))
                    s_isoGridSquareClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            }
            if (!failed && s_isoGridSquareIsSolidMethod == nullptr)
                ensure((s_isoGridSquareIsSolidMethod = env->GetMethodID(s_isoGridSquareClass, "isSolid", "()Z")) != nullptr);
            if (!failed && s_isoGridSquareIsBlockedToMethod == nullptr)
                ensure((s_isoGridSquareIsBlockedToMethod = env->GetMethodID(s_isoGridSquareClass, "isBlockedTo", "(Lzombie/iso/IsoGridSquare;)Z")) != nullptr);
            if (!failed && s_uiManagerGetTileFromMouseMethod == nullptr) {
                if (s_uiManagerClass2 == nullptr) {
                    jclass localClass = FindClassSafe(env, "zombie/ui/UIManager");
                    if (ensure(localClass != nullptr))
                        s_uiManagerClass2 = static_cast<jclass>(env->NewGlobalRef(localClass));
                }
                if (s_uiManagerClass2 != nullptr)
                    ensure((s_uiManagerGetTileFromMouseMethod = env->GetStaticMethodID(s_uiManagerClass2, "getTileFromMouse", "(DDD)Lzombie/iso/Vector2;")) != nullptr);
            }
            if (!failed && s_gameKeyboardIsKeyDownMethod == nullptr) {
                if (s_gameKeyboardClass == nullptr) {
                    jclass localClass = FindClassSafe(env, "zombie/input/GameKeyboard");
                    if (ensure(localClass != nullptr))
                        s_gameKeyboardClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                }
                if (s_gameKeyboardClass != nullptr)
                    ensure((s_gameKeyboardIsKeyDownMethod = env->GetStaticMethodID(s_gameKeyboardClass, "isKeyDown", "(I)Z")) != nullptr);
            }
            if (!failed && s_vector2XField == nullptr) {
                if (s_vector2Class == nullptr) {
                    jclass localClass = FindClassSafe(env, "zombie/iso/Vector2");
                    if (ensure(localClass != nullptr))
                        s_vector2Class = static_cast<jclass>(env->NewGlobalRef(localClass));
                }
                if (s_vector2Class != nullptr) {
                    ensure((s_vector2XField = env->GetFieldID(s_vector2Class, "x", "F")) != nullptr);
                    ensure((s_vector2YField = env->GetFieldID(s_vector2Class, "y", "F")) != nullptr);
                }
            }
        };

        bool failed = false;
        resolve(failed);
        if (failed) {
            // No se pudo resolver la cadena JNI: abortar teleport si habia uno.
            bTeleportPending = false;
            s_leftWasDown = false;
            return;
        }

        auto now = std::chrono::steady_clock::now( );

        // Helper: obtener el IsoGridSquare del tile (x,y,z).
        auto getSquare = [&](jint x, jint y, jint z) -> jobject {
            jobject worldObj = env->GetStaticObjectField(s_isoWorldClass, s_isoWorldInstanceField);
            if (env->ExceptionCheck( ) || worldObj == nullptr) {
                env->ExceptionClear( );
                return nullptr;
            }
            jobject cellObj = env->CallObjectMethod(worldObj, s_isoWorldGetCellMethod);
            env->DeleteLocalRef(worldObj);
            if (env->ExceptionCheck( ) || cellObj == nullptr) {
                env->ExceptionClear( );
                return nullptr;
            }
            jobject sq = env->CallObjectMethod(cellObj, s_isoCellGetGridSquareMethod, x, y, z);
            env->DeleteLocalRef(cellObj);
            if (env->ExceptionCheck( )) {
                env->ExceptionClear( );
                return nullptr;
            }
            return sq;
        };

        // 1) Deteccion de clic en el mapa M (solo si esta armado).
        if (bTeleportArm) {
            // Buscar un UIWorldMap visible en UIManager.getUI().
            jobject activeMapObj = nullptr;
            jobject uiListObj = env->CallStaticObjectMethod(s_uiManagerClass, s_uiManagerGetUIMethod);
            if (!env->ExceptionCheck( ) && uiListObj != nullptr) {
                jint uiCount = env->CallIntMethod(uiListObj, s_uiListSizeMethod);
                env->ExceptionClear( );
                for (jint i = 0; i < uiCount && activeMapObj == nullptr; ++i) {
                    jobject elemObj = env->CallObjectMethod(uiListObj, s_uiListGetMethod, i);
                    if (env->ExceptionCheck( ) || elemObj == nullptr) {
                        env->ExceptionClear( );
                        continue;
                    }
                    if (env->IsInstanceOf(elemObj, s_uiWorldMapClass)
                        && env->GetBooleanField(elemObj, s_uiWorldMapVisibleField)) {
                        // Tomar el local ref del loop como activeMapObj (no se borra aqui).
                        activeMapObj = elemObj;
                    } else {
                        env->DeleteLocalRef(elemObj);
                    }
                }
                env->DeleteLocalRef(uiListObj);
            } else {
                env->ExceptionClear( );
            }

            if (activeMapObj != nullptr) {
                jboolean down = env->CallStaticBooleanMethod(s_mouseClass, s_mouseIsButtonDownMethod, (jint)0);
                env->ExceptionClear( );
                if (down && !s_leftWasDown) {
                    // Press edge: recordar posicion del press.
                    s_pressX = (float)env->functions->CallStaticIntMethod(env, s_mouseClass, s_mouseGetXAMethod);
                    env->ExceptionClear( );
                    s_pressY = (float)env->functions->CallStaticIntMethod(env, s_mouseClass, s_mouseGetYAMethod);
                    env->ExceptionClear( );
                    s_leftWasDown = true;
                } else if (!down && s_leftWasDown) {
                    // Release edge: clic si el cursor casi no se movio (<6px).
                    float relX = (float)env->functions->CallStaticIntMethod(env, s_mouseClass, s_mouseGetXAMethod);
                    env->ExceptionClear( );
                    float relY = (float)env->functions->CallStaticIntMethod(env, s_mouseClass, s_mouseGetYAMethod);
                    env->ExceptionClear( );
                    float ddx = relX - s_pressX;
                    float ddy = relY - s_pressY;
                    s_leftWasDown = false;
                    if (std::sqrt(ddx * ddx + ddy * ddy) < 6.0f) {
                        // Clic -> destino = celda bajo el cursor.
                        jobject apiV1Obj = env->CallObjectMethod(activeMapObj, s_uiWorldMapGetAPIv1Method);
                        if (!env->ExceptionCheck( ) && apiV1Obj != nullptr) {
                            float wx = env->CallFloatMethod(apiV1Obj, s_uiWorldMapV1MouseToWorldXMethod);
                            env->ExceptionClear( );
                            float wy = env->CallFloatMethod(apiV1Obj, s_uiWorldMapV1MouseToWorldYMethod);
                            env->ExceptionClear( );
                            fTeleportTargetX = std::floor(wx) + 0.5f;
                            fTeleportTargetY = std::floor(wy) + 0.5f;
                            bTeleportPending = true;
                            s_lastMoveTime = now;
                            // Salir del vehiculo si estamos dentro (patron TeleportPacket).
                            jobject localPlayerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_isoPlayerGetInstanceMethod);
                            if (!env->ExceptionCheck( ) && localPlayerObj != nullptr) {
                                env->CallVoidMethod(localPlayerObj, s_isoPlayerEnsureNotInVehicleMethod);
                                env->ExceptionClear( );
                                env->DeleteLocalRef(localPlayerObj);
                            } else {
                                env->ExceptionClear( );
                            }
                            env->DeleteLocalRef(apiV1Obj);
                        } else {
                            env->ExceptionClear( );
                        }
                    }
                }
                env->DeleteLocalRef(activeMapObj);
            } else {
                // Mapa no abierto: resetear estado de clic del mapa.
                s_leftWasDown = false;

                // Clic en el mundo visible: Shift + clic izquierdo (sin arrastre, <6px)
                // convierte el cursor a tile con UIManager.getTileFromMouse(mxw, myw, z)
                // (la misma conversion que usa el juego para caminar con el clic derecho).
                // Se evita el clic normal (atacar) exigiendo Shift.
                jboolean shiftDown = env->CallStaticBooleanMethod(s_gameKeyboardClass, s_gameKeyboardIsKeyDownMethod, (jint)42); // LSHIFT
                if (shiftDown == 0)
                    shiftDown = env->CallStaticBooleanMethod(s_gameKeyboardClass, s_gameKeyboardIsKeyDownMethod, (jint)54); // RSHIFT
                env->ExceptionClear( );

                if (shiftDown) {
                    jboolean down = env->CallStaticBooleanMethod(s_mouseClass, s_mouseIsButtonDownMethod, (jint)0);
                    env->ExceptionClear( );
                    if (down && !s_worldLeftWasDown) {
                        s_worldPressX = (float)env->functions->CallStaticIntMethod(env, s_mouseClass, s_mouseGetXAMethod);
                        env->ExceptionClear( );
                        s_worldPressY = (float)env->functions->CallStaticIntMethod(env, s_mouseClass, s_mouseGetYAMethod);
                        env->ExceptionClear( );
                        s_worldLeftWasDown = true;
                    } else if (!down && s_worldLeftWasDown) {
                        float relX = (float)env->functions->CallStaticIntMethod(env, s_mouseClass, s_mouseGetXAMethod);
                        env->ExceptionClear( );
                        float relY = (float)env->functions->CallStaticIntMethod(env, s_mouseClass, s_mouseGetYAMethod);
                        env->ExceptionClear( );
                        float ddx = relX - s_worldPressX;
                        float ddy = relY - s_worldPressY;
                        s_worldLeftWasDown = false;
                        if (std::sqrt(ddx * ddx + ddy * ddy) < 6.0f && s_uiManagerGetTileFromMouseMethod != nullptr) {
                            jobject localPlayerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_isoPlayerGetInstanceMethod);
                            if (!env->ExceptionCheck( ) && localPlayerObj != nullptr) {
                                float pz = env->CallFloatMethod(localPlayerObj, s_isoPlayerGetZMethod);
                                env->ExceptionClear( );
                                // El juego llama getTileFromMouse(mxw, myw, ...) con mxw/myw =
                                // Mouse.getX()/getY() (CON zoom) - ver UIManager.java:533-536.
                                // getXA/getYA (sin zoom) solo sirven para detectar el arrastre.
                                float mwX = (float)env->functions->CallStaticIntMethod(env, s_mouseClass, s_mouseGetXMethod);
                                env->ExceptionClear( );
                                float mwY = (float)env->functions->CallStaticIntMethod(env, s_mouseClass, s_mouseGetYMethod);
                                env->ExceptionClear( );
                                jobject vec = env->CallStaticObjectMethod(s_uiManagerClass2, s_uiManagerGetTileFromMouseMethod, (jdouble)mwX, (jdouble)mwY, (jdouble)(jint)std::floor(pz));
                                if (!env->ExceptionCheck( ) && vec != nullptr) {
                                    fTeleportTargetX = env->GetFloatField(vec, s_vector2XField) + 0.5f;
                                    fTeleportTargetY = env->GetFloatField(vec, s_vector2YField) + 0.5f;
                                    env->ExceptionClear( );
                                    bTeleportPending = true;
                                    s_lastMoveTime = now;
                                    // Salir del vehiculo si estamos dentro (patron TeleportPacket).
                                    env->CallVoidMethod(localPlayerObj, s_isoPlayerEnsureNotInVehicleMethod);
                                    env->ExceptionClear( );
                                    env->DeleteLocalRef(vec);
                                } else {
                                    env->ExceptionClear( );
                                }
                                env->DeleteLocalRef(localPlayerObj);
                            } else {
                                env->ExceptionClear( );
                            }
                        }
                    } else if (!down) {
                        s_worldLeftWasDown = false;
                    }
                } else {
                    s_worldLeftWasDown = false;
                }
            }
        }

        // 2) Movimiento smooth hacia el destino.
        if (bTeleportPending) {
            jobject localPlayerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_isoPlayerGetInstanceMethod);
            if (env->ExceptionCheck( ) || localPlayerObj == nullptr) {
                env->ExceptionClear( );
                bTeleportPending = false;
                return;
            }

            float px = env->CallFloatMethod(localPlayerObj, s_isoPlayerGetXMethod);
            env->ExceptionClear( );
            float py = env->CallFloatMethod(localPlayerObj, s_isoPlayerGetYMethod);
            env->ExceptionClear( );
            float pz = env->CallFloatMethod(localPlayerObj, s_isoPlayerGetZMethod);
            env->ExceptionClear( );

            // dt clamp a 100ms (evita saltos tras pausa/loading).
            float dt = std::chrono::duration<float>(now - s_lastMoveTime).count( );
            s_lastMoveTime = now;
            if (dt < 0.0f)
                dt = 0.0f;
            if (dt > 0.1f)
                dt = 0.1f;
            float step = fTeleportSpeed * dt;

            float dx = fTeleportTargetX - px;
            float dy = fTeleportTargetY - py;
            float dist = std::sqrt(dx * dx + dy * dy);

            if (dist <= step) {
                // Llegamos: snap al destino exacto.
                env->CallFloatMethod(localPlayerObj, s_isoPlayerSetXMethod, fTeleportTargetX);
                env->CallFloatMethod(localPlayerObj, s_isoPlayerSetYMethod, fTeleportTargetY);
                env->CallFloatMethod(localPlayerObj, s_isoPlayerSetLastXMethod, fTeleportTargetX);
                env->CallFloatMethod(localPlayerObj, s_isoPlayerSetLastYMethod, fTeleportTargetY);
                env->ExceptionClear( );
                bTeleportPending = false;
            } else {
                float nx = px + dx / dist * step;
                float ny = py + dy / dist * step;

                // Terrain check del paso: tile destino no null, no solid y sin
                // pared/ventana/puerta/stairs bloqueante desde el tile actual.
                bool blocked = false;
                jobject curSq = getSquare((jint)std::floor(px), (jint)std::floor(py), (jint)std::floor(pz));
                jobject nxtSq = getSquare((jint)std::floor(nx), (jint)std::floor(ny), (jint)std::floor(pz));
                if (curSq == nullptr || nxtSq == nullptr) {
                    blocked = true;
                } else {
                    if (env->CallBooleanMethod(nxtSq, s_isoGridSquareIsSolidMethod))
                        blocked = true;
                    else if (env->CallBooleanMethod(curSq, s_isoGridSquareIsBlockedToMethod, nxtSq))
                        blocked = true;
                    env->ExceptionClear( );
                }
                if (curSq != nullptr)
                    env->DeleteLocalRef(curSq);
                if (nxtSq != nullptr)
                    env->DeleteLocalRef(nxtSq);

                if (blocked) {
                    // Obstaculo en el trayecto: abortar y dejar al jugador donde esta.
                    bTeleportPending = false;
                } else {
                    env->CallFloatMethod(localPlayerObj, s_isoPlayerSetXMethod, nx);
                    env->CallFloatMethod(localPlayerObj, s_isoPlayerSetYMethod, ny);
                    env->CallFloatMethod(localPlayerObj, s_isoPlayerSetLastXMethod, nx);
                    env->CallFloatMethod(localPlayerObj, s_isoPlayerSetLastYMethod, ny);
                    env->ExceptionClear( );
                }
            }

            env->DeleteLocalRef(localPlayerObj);
        }
    }

    // Refresco de posiciones de lejanos via VoiceManagerData.data (SyncRadioData):
    // cada cliente envia cada ~3s su posicion al server (UpdateChannelsRoaming, la
    // entrada 0 del radioData es SIEMPRE su propia posicion) y el server la reenvia
    // a TODOS los conectados sin filtrar por faccion ni relevancia (receiveSyncRadioData).
    // En el receptor, la lista estatica VoiceManagerData.data (indice = onlineId)
    // conserva esas posiciones. Solo lectura de datos ya presentes => indetectable.
    // Se llama cada ciclo desde Update(); el cache g_MapPlayerCache alimenta el HUD
    // y ApplyWorldMapAllPlayers, asi que los jugadores lejanos dejan de tener la
    // posicion congelada (hasta el TTL) y se refrescan en tiempo real (~3s).
    void ApplyRadioPositions(JNIEnv* env) {
        if (env == nullptr)
            return;

        if (!bRefreshViaRadio)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        // Cache de refs globales (una sola vez).
        static jclass s_vmdClass = nullptr;
        static jclass s_radioDataClass = nullptr;
        static jclass s_arrayListClass = nullptr;
        static jfieldID s_dataField = nullptr;
        static jfieldID s_radioDataField = nullptr;
        static jfieldID s_xField = nullptr;
        static jfieldID s_yField = nullptr;
        static jmethodID s_listSizeMethod = nullptr;
        static jmethodID s_listGetMethod = nullptr;
        static jclass s_isoPlayerClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jmethodID s_getOnlineIDMethod = nullptr;

        // Clase VoiceManagerData.
        if (s_vmdClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/core/raknet/VoiceManagerData");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                return;
            }
            s_vmdClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        // Campo estatico data (ArrayList indexado por onlineId).
        if (s_dataField == nullptr) {
            s_dataField = env->GetStaticFieldID(s_vmdClass, "data", "Ljava/util/ArrayList;");
            if (env->ExceptionCheck( ) || s_dataField == nullptr) {
                env->ExceptionClear( );
                return;
            }
        }

        jobject dataListObj = env->GetStaticObjectField(s_vmdClass, s_dataField);
        if (env->ExceptionCheck( ) || dataListObj == nullptr) {
            env->ExceptionClear( );
            return;
        }

        // ArrayList size/get.
        if (s_arrayListClass == nullptr) {
            jclass localClass = FindClassSafe(env, "java/util/ArrayList");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(dataListObj);
                return;
            }
            s_arrayListClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }
        if (s_listSizeMethod == nullptr) {
            s_listSizeMethod = env->GetMethodID(s_arrayListClass, "size", "()I");
            if (env->ExceptionCheck( ) || s_listSizeMethod == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(dataListObj);
                return;
            }
        }
        if (s_listGetMethod == nullptr) {
            s_listGetMethod = env->GetMethodID(s_arrayListClass, "get", "(I)Ljava/lang/Object;");
            if (env->ExceptionCheck( ) || s_listGetMethod == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(dataListObj);
                return;
            }
        }

        // Campo de instancia radioData (ArrayList<RadioData>).
        if (s_radioDataField == nullptr) {
            s_radioDataField = env->GetFieldID(s_vmdClass, "radioData", "Ljava/util/ArrayList;");
            if (env->ExceptionCheck( ) || s_radioDataField == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(dataListObj);
                return;
            }
        }

        // Clase RadioData (inner).
        if (s_radioDataClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/core/raknet/VoiceManagerData$RadioData");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(dataListObj);
                return;
            }
            s_radioDataClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        // Campos x/y (shorts).
        if (s_xField == nullptr) {
            s_xField = env->GetFieldID(s_radioDataClass, "x", "S");
            if (env->ExceptionCheck( ) || s_xField == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(dataListObj);
                return;
            }
        }
        if (s_yField == nullptr) {
            s_yField = env->GetFieldID(s_radioDataClass, "y", "S");
            if (env->ExceptionCheck( ) || s_yField == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(dataListObj);
                return;
            }
        }

        // Online ID del jugador local para excluirlo del cache (no debe mostrarse a
        // si mismo en el mapa M ni en el HUD de jugadores).
        short localOnlineId = -1;
        if (s_isoPlayerClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
            if (localClass == nullptr) {
                env->ExceptionClear( );
            } else {
                s_isoPlayerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
            }
        }
        if (s_getInstanceMethod == nullptr && s_isoPlayerClass != nullptr) {
            s_getInstanceMethod = env->GetStaticMethodID(s_isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
            if (env->ExceptionCheck( ) || s_getInstanceMethod == nullptr) {
                env->ExceptionClear( );
                s_getInstanceMethod = nullptr;
            }
        }
        if (s_getOnlineIDMethod == nullptr && s_isoPlayerClass != nullptr) {
            s_getOnlineIDMethod = env->GetMethodID(s_isoPlayerClass, "getOnlineID", "()S");
            if (env->ExceptionCheck( ) || s_getOnlineIDMethod == nullptr) {
                env->ExceptionClear( );
                s_getOnlineIDMethod = nullptr;
            }
        }
        if (s_getInstanceMethod != nullptr && s_getOnlineIDMethod != nullptr) {
            jobject localPlayerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_getInstanceMethod);
            if (!env->ExceptionCheck( ) && localPlayerObj != nullptr) {
                localOnlineId = env->functions->CallShortMethod(env, localPlayerObj, s_getOnlineIDMethod);
                env->ExceptionClear( );
                env->DeleteLocalRef(localPlayerObj);
            } else {
                env->ExceptionClear( );
            }
        }

        auto now = std::chrono::steady_clock::now( );
        jint count = env->CallIntMethod(dataListObj, s_listSizeMethod);
        env->ExceptionClear( );

        for (jint i = 0; i < count; ++i) {
            // El indice i del ArrayList data == onlineId del jugador (VoiceManagerData.get()
            // rellena hasta onlineId). Las entradas vacias (sin SyncRadioData recibido)
            // tienen radioData.size() == 0 -> se descartan.
            jobject vmdObj = env->CallObjectMethod(dataListObj, s_listGetMethod, i);
            if (env->ExceptionCheck( ) || vmdObj == nullptr) {
                env->ExceptionClear( );
                continue;
            }

            jobject radioDataListObj = env->GetObjectField(vmdObj, s_radioDataField);
            env->DeleteLocalRef(vmdObj);
            if (env->ExceptionCheck( ) || radioDataListObj == nullptr) {
                env->ExceptionClear( );
                continue;
            }

            jint radioCount = env->CallIntMethod(radioDataListObj, s_listSizeMethod);
            env->ExceptionClear( );

            // La entrada 0 del radioData del emisor es su propia posicion
            // (RadioData(GetMaxDistance(), player.getX(), player.getY())).
            if (radioCount > 0) {
                jobject rdObj = env->CallObjectMethod(radioDataListObj, s_listGetMethod, 0);
                if (!env->ExceptionCheck( ) && rdObj != nullptr) {
                    jshort rx = env->functions->GetShortField(env, rdObj, s_xField);
                    jshort ry = env->functions->GetShortField(env, rdObj, s_yField);
                    env->ExceptionClear( );

                    short oid = (short)i;
                    if (oid != localOnlineId && (rx != 0 || ry != 0)) {
                        std::lock_guard<std::mutex> cacheLock(g_DataMutex);
                        auto& entry = g_MapPlayerCache[oid];
                        // Preservar nombre/invisible/disguised del scan IDToPlayerMap si existen.
                        if (entry.name.empty( ))
                            entry.name = "Player";
                        entry.x = static_cast<float>(rx);
                        entry.y = static_cast<float>(ry);
                        entry.onlineID = oid;
                        entry.lastSeen = now;
                    }
                    env->DeleteLocalRef(rdObj);
                } else {
                    env->ExceptionClear( );
                }
            }

            env->DeleteLocalRef(radioDataListObj);
        }

        env->DeleteLocalRef(dataListObj);
    }

    // Max Zoom: amplia el tope de zoom del juego sobrescribiendo el array
    // MultiTextureFBO2.zoomLevels (privado). El scroll (getNextZoom) navega esos
    // niveles y getMaxZoom() = zoomLevels[0], asi que insertar el nuevo tope como
    // primer elemento amplia el maximo. El juego resetea zoomLevels en
    // setZoomLevelsFromOption (cambio de resolucion / carga), por eso se re-aplica
    // cada frame desde el hook de swap. Al desactivar se restaura el array original.
    void ApplyMaxZoom(JNIEnv* env) {
        if (env == nullptr)
            return;

        static bool s_wasOn = false;

        // Si esta apagado y nunca estuvo encendido: no hacer nada (evita JNI por frame).
        if (!bMaxZoom && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        // Cachear clases, methodID y fieldID como global refs para no buscar cada frame.
        // Cadena objetivo: Core.getInstance().offscreenBuffer.zoomLevels / zoomedInLevel / zoomedOutLevel
        static jclass s_coreClass = nullptr;
        static jclass s_fboClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jfieldID s_offscreenBufferField = nullptr;
        static jfieldID s_zoomLevelsField = nullptr;
        static jfieldID s_zoomedInLevelField = nullptr;
        static jfieldID s_zoomedOutLevelField = nullptr;
        static jfieldID s_targetZoomField = nullptr;

        if (s_coreClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/core/Core");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_coreClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_getInstanceMethod == nullptr) {
            s_getInstanceMethod = env->GetStaticMethodID(s_coreClass, "getInstance", "()Lzombie/core/Core;");
            if (env->ExceptionCheck( ) || s_getInstanceMethod == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
        }

        jobject coreObj = env->CallStaticObjectMethod(s_coreClass, s_getInstanceMethod);
        if (env->ExceptionCheck( ) || coreObj == nullptr) {
            env->ExceptionClear( );
            s_wasOn = false;
            return;
        }

        if (s_offscreenBufferField == nullptr) {
            s_offscreenBufferField = env->GetFieldID(s_coreClass, "offscreenBuffer", "Lzombie/core/textures/MultiTextureFBO2;");
            if (env->ExceptionCheck( ) || s_offscreenBufferField == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(coreObj);
                s_wasOn = false;
                return;
            }
        }

        jobject fboObj = env->GetObjectField(coreObj, s_offscreenBufferField);
        env->DeleteLocalRef(coreObj);
        if (env->ExceptionCheck( ) || fboObj == nullptr) {
            env->ExceptionClear( );
            s_wasOn = false;
            return;
        }

        if (s_fboClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/core/textures/MultiTextureFBO2");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(fboObj);
                s_wasOn = false;
                return;
            }
            s_fboClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_zoomLevelsField == nullptr) {
            s_zoomLevelsField = env->GetFieldID(s_fboClass, "zoomLevels", "[F");
            if (env->ExceptionCheck( ) || s_zoomLevelsField == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(fboObj);
                s_wasOn = false;
                return;
            }
        }
        if (s_zoomedInLevelField == nullptr) {
            s_zoomedInLevelField = env->GetFieldID(s_fboClass, "zoomedInLevel", "F");
            if (env->ExceptionCheck( ) || s_zoomedInLevelField == nullptr) {
                env->ExceptionClear( );
                s_zoomedInLevelField = nullptr;
            }
        }
        if (s_zoomedOutLevelField == nullptr) {
            s_zoomedOutLevelField = env->GetFieldID(s_fboClass, "zoomedOutLevel", "F");
            if (env->ExceptionCheck( ) || s_zoomedOutLevelField == nullptr) {
                env->ExceptionClear( );
                s_zoomedOutLevelField = nullptr;
            }
        }
        if (s_targetZoomField == nullptr) {
            s_targetZoomField = env->GetFieldID(s_fboClass, "targetZoom", "[F");
            if (env->ExceptionCheck( ) || s_targetZoomField == nullptr) {
                env->ExceptionClear( );
                s_targetZoomField = nullptr;
            }
        }

        // Guardar los niveles originales (copia) para restaurarlos en OFF.
        // Nota: este jni.h local no expone SetObjectField/arrays como wrappers,
        // se usa env->functions-> (patron CallStaticFloatMethod en Update()).
        static std::vector<float> s_originalLevels;
        static jfloatArray s_customArr = nullptr;   // global ref cacheado (reusar por frame)
        static float s_builtMax = 0.0f;
        if (s_originalLevels.empty( )) {
            jobject original = env->GetObjectField(fboObj, s_zoomLevelsField);
            if (!env->ExceptionCheck( ) && original != nullptr) {
                jfloatArray originalArr = static_cast<jfloatArray>(original);
                jsize len = env->functions->GetArrayLength(env, originalArr);
                if (len > 0) {
                    s_originalLevels.resize(len);
                    env->functions->GetFloatArrayRegion(env, originalArr, 0, len, s_originalLevels.data( ));
                }
            } else {
                env->ExceptionClear( );
            }
            env->DeleteLocalRef(original);
        }

        if (bMaxZoom) {
            // Construir (o reusar) el array con el nuevo tope al frente:
            // {fMaxZoomLimit, 2.5, 2.25, ..., 0.25}. Solo se reconstruye si cambia el slider.
            // El jfloatArray se cachea como global ref y se reusa cada frame (sin NewFloatArray
            // por frame -> menos GC pressure). Se elimina al reconstruir o al apagar el cheat.
            static std::vector<float> s_customLevels;
            if (s_customLevels.empty( ) || s_builtMax != fMaxZoomLimit) {
                static const float kDefaultLevels[] = {2.5F, 2.25F, 2.0F, 1.75F, 1.5F, 1.25F, 1.0F, 0.75F, 0.5F, 0.25F};
                int count = static_cast<int>(sizeof(kDefaultLevels) / sizeof(kDefaultLevels[0]));
                s_customLevels.clear( );
                if (fMaxZoomLimit > 2.5F)
                    s_customLevels.push_back(fMaxZoomLimit);
                for (int i = 0; i < count; i++)
                    s_customLevels.push_back(kDefaultLevels[i]);

                // Si el jugador esta en un nivel custom previo (p.ej. el max anterior
                // que quedo fuera del nuevo array), getNextZoom no lo encuentra y la
                // rueda se clava. Mantenerlo en el array (orden descendente) para que
                // la navegacion siga funcionando: subir va al nuevo max, bajar a 2.5.
                if (s_targetZoomField != nullptr) {
                    jobject tzObj = env->GetObjectField(fboObj, s_targetZoomField);
                    if (!env->ExceptionCheck( ) && tzObj != nullptr) {
                        jfloatArray tzArr = static_cast<jfloatArray>(tzObj);
                        jfloat curTarget = 0.0f;
                        env->functions->GetFloatArrayRegion(env, tzArr, 0, 1, &curTarget);
                        if (!env->ExceptionCheck( ) && curTarget > 2.5F && curTarget < fMaxZoomLimit) {
                            auto it = s_customLevels.begin( );
                            ++it;
                            s_customLevels.insert(it, curTarget);
                        }
                    } else {
                        env->ExceptionClear( );
                    }
                    env->DeleteLocalRef(tzObj);
                }

                s_builtMax = fMaxZoomLimit;

                // (Re)crear el array cacheado solo cuando cambian los niveles.
                if (s_customArr != nullptr) {
                    env->DeleteGlobalRef(s_customArr);
                    s_customArr = nullptr;
                }
                jfloatArray newArr = env->functions->NewFloatArray(env, static_cast<jsize>(s_customLevels.size( )));
                if (newArr == nullptr || env->ExceptionCheck( )) {
                    env->ExceptionClear( );
                    env->DeleteLocalRef(fboObj);
                    s_wasOn = false;
                    return;
                }
                env->functions->SetFloatArrayRegion(env, newArr, 0, static_cast<jsize>(s_customLevels.size( )), s_customLevels.data( ));
                env->ExceptionClear( );
                s_customArr = static_cast<jfloatArray>(env->NewGlobalRef(newArr));
                env->DeleteLocalRef(newArr);
            }

            // Aplicar el array cacheado cada frame (sin alocar por frame).
            if (s_customArr != nullptr) {
                env->functions->SetObjectField(env, fboObj, s_zoomLevelsField, s_customArr);
                env->ExceptionClear( );
            } else {
                env->DeleteLocalRef(fboObj);
                s_wasOn = false;
                return;
            }

            // Auto-zoom (vehiculo/ajuste) usa zoomedOutLevel = zoomLevels[0].
            if (s_zoomedOutLevelField != nullptr) {
                env->SetFloatField(fboObj, s_zoomedOutLevelField, fMaxZoomLimit);
                env->ExceptionClear( );
            }

            // Si el jugador estaba en un nivel por encima del nuevo max (slider bajado),
            // clampear targetZoom al nuevo max para que getNextZoom vuelva a encontrarlo.
            if (s_targetZoomField != nullptr && fMaxZoomLimit > 2.5F) {
                jobject tzObj = env->GetObjectField(fboObj, s_targetZoomField);
                if (!env->ExceptionCheck( ) && tzObj != nullptr) {
                    jfloatArray tzArr = static_cast<jfloatArray>(tzObj);
                    jfloat curTarget = 0.0f;
                    env->functions->GetFloatArrayRegion(env, tzArr, 0, 1, &curTarget);
                    if (!env->ExceptionCheck( )) {
                        if (curTarget > fMaxZoomLimit) {
                            jfloat clampVal = fMaxZoomLimit;
                            env->functions->SetFloatArrayRegion(env, tzArr, 0, 1, &clampVal);
                        }
                        env->ExceptionClear( );
                    } else {
                        env->ExceptionClear( );
                    }
                } else {
                    env->ExceptionClear( );
                }
                env->DeleteLocalRef(tzObj);
            }
        } else if (!s_originalLevels.empty( )) {
            // Transicion OFF: restaurar el array original y el auto-zoom real.
            // Liberar el global ref cacheado (el juego pasa a usar su array original).
            if (s_customArr != nullptr) {
                env->DeleteGlobalRef(s_customArr);
                s_customArr = nullptr;
            }
            jfloatArray origArr = env->functions->NewFloatArray(env, static_cast<jsize>(s_originalLevels.size( )));
            if (origArr != nullptr && !env->ExceptionCheck( )) {
                env->functions->SetFloatArrayRegion(env, origArr, 0, static_cast<jsize>(s_originalLevels.size( )), s_originalLevels.data( ));
                env->ExceptionClear( );
                env->functions->SetObjectField(env, fboObj, s_zoomLevelsField, origArr);
                env->ExceptionClear( );
                env->DeleteLocalRef(origArr);
            } else {
                env->ExceptionClear( );
            }
            if (s_zoomedInLevelField != nullptr) {
                env->SetFloatField(fboObj, s_zoomedInLevelField, s_originalLevels.back( ));
                env->ExceptionClear( );
            }
            if (s_zoomedOutLevelField != nullptr) {
                env->SetFloatField(fboObj, s_zoomedOutLevelField, s_originalLevels.front( ));
                env->ExceptionClear( );
            }
            // Al volver al array original, si el jugador estaba en un nivel ampliado
            // (por encima del max vanilla 2.5) clampear targetZoom para que la rueda
            // vuelva a encontrar el nivel y el zoom regrese a un valor valido.
            if (s_targetZoomField != nullptr) {
                jobject tzObj = env->GetObjectField(fboObj, s_targetZoomField);
                if (!env->ExceptionCheck( ) && tzObj != nullptr) {
                    jfloatArray tzArr = static_cast<jfloatArray>(tzObj);
                    jfloat curTarget = 0.0f;
                    env->functions->GetFloatArrayRegion(env, tzArr, 0, 1, &curTarget);
                    if (!env->ExceptionCheck( )) {
                        if (curTarget > s_originalLevels.front( )) {
                            jfloat clampVal = s_originalLevels.front( );
                            env->functions->SetFloatArrayRegion(env, tzArr, 0, 1, &clampVal);
                        }
                        env->ExceptionClear( );
                    } else {
                        env->ExceptionClear( );
                    }
                } else {
                    env->ExceptionClear( );
                }
                env->DeleteLocalRef(tzObj);
            }
        }

        env->DeleteLocalRef(fboObj);

        s_wasOn = bMaxZoom;
    }

    void ApplyZombiesDontAttack(JNIEnv* env) {
        static bool s_wasOn = false;
        if (!bZombiesDontAttack && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        static jclass s_sysDisablerClass = nullptr;
        static jfieldID s_zombiesDontAttackField = nullptr;

        if (s_sysDisablerClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/SystemDisabler");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_sysDisablerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_zombiesDontAttackField == nullptr) {
            s_zombiesDontAttackField = env->GetStaticFieldID(s_sysDisablerClass, "zombiesDontAttack", "Z");
            if (env->ExceptionCheck( ) || s_zombiesDontAttackField == nullptr) {
                env->ExceptionClear( );
                s_zombiesDontAttackField = nullptr;
                s_wasOn = false;
                return;
            }
        }

        env->SetStaticBooleanField(s_sysDisablerClass, s_zombiesDontAttackField, (jboolean)1);
        env->ExceptionClear( );

        s_wasOn = bZombiesDontAttack;

        if (!bZombiesDontAttack) {
            env->SetStaticBooleanField(s_sysDisablerClass, s_zombiesDontAttackField, (jboolean)0);
            env->ExceptionClear( );
        }
    }

    // No Bad Moodles: fuerza los CharacterStat que alimentan los moodles malos a
    // su minimo (0) mientras el toggle individual este activo. Los moodles se
    // derivan 100% de estos stats en Moodle.Update(), asi que forzarlos a 0 hace
    // que el moodle no aparezca. Se llama CADA FRAME desde hkWglSwapBuffers (patron
    // ApplyAlwaysDay): en MP el server re-sincroniza los stats reales ~1s via
    // PlayerStatsPacket (NetworkPlayerManager.syncStats -> Stats.load), pisando los
    // 0 forzados. A 50ms habia hasta ~3 frames de flick del moodle por sync; por
    // frame la ventana queda a maximo 1 frame (~16ms), imperceptible.
    // Indetectable: los stats los calcula el cliente y el servidor solo sincroniza
    // BodyDamage.ZOMBIE_INFECTION.
    void ApplyNoBadMoodles(JNIEnv* env) {
        if (env == nullptr)
            return;

        // Early-exit rapido: si ningun toggle esta activo no hacer JNI (0 overhead
        // por frame, mismo patron que los demas Apply*).
        if (!bNoBadMoodlesPanic && !bNoBadMoodlesStress && !bNoBadMoodlesBoredom
            && !bNoBadMoodlesUnhappiness && !bNoBadMoodlesDrunk && !bNoBadMoodlesDiscomfort
            && !bNoBadMoodlesTired && !bNoBadMoodlesHungry && !bNoBadMoodlesThirsty
            && !bNoBadMoodlesPain && !bNoBadMoodlesWet && !bNoBadMoodlesSick) {
            return;
        }

        // Blindaje: libera todos los local refs de este frame al salir.
        // Nota: se llama desde hkWglSwapBuffers fuera del frame de Update(); anidar frames es valido.
        JNILocalFrameGuard frameGuard(env);

        // Cachear clases y fieldIDs (static refs OK: se usa en el hilo Java de render).
        static jclass s_isoPlayerClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jclass s_charStatClass = nullptr;
        static jmethodID s_getStatsMethod = nullptr;
        static jclass s_statsClass = nullptr;
        static jmethodID s_setStatMethod = nullptr;
        static jfieldID s_panicField = nullptr;
        static jfieldID s_stressField = nullptr;
        static jfieldID s_nicotineField = nullptr;
        static jfieldID s_boredomField = nullptr;
        static jfieldID s_unhappinessField = nullptr;
        static jfieldID s_intoxicationField = nullptr;
        static jfieldID s_discomfortField = nullptr;
        static jfieldID s_fatigueField = nullptr;
        static jfieldID s_hungerField = nullptr;
        static jfieldID s_thirstField = nullptr;
        static jfieldID s_painField = nullptr;
        static jfieldID s_wetnessField = nullptr;
        static jfieldID s_sicknessField = nullptr;

        // Resolver una sola vez el IsoPlayer + CharacterStat (global refs).
        if (s_isoPlayerClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                return;
            }
            s_isoPlayerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }
        if (s_getInstanceMethod == nullptr) {
            s_getInstanceMethod = env->GetStaticMethodID(s_isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
            if (env->ExceptionCheck( ) || s_getInstanceMethod == nullptr) {
                env->ExceptionClear( );
                s_getInstanceMethod = nullptr;
            }
        }
        if (s_getInstanceMethod == nullptr)
            return;

        if (s_charStatClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/characters/CharacterStat");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                return;
            }
            s_charStatClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_getStatsMethod == nullptr) {
            s_getStatsMethod = env->GetMethodID(s_isoPlayerClass, "getStats", "()Lzombie/characters/Stats;");
            if (env->ExceptionCheck( ) || s_getStatsMethod == nullptr) {
                env->ExceptionClear( );
                s_getStatsMethod = nullptr;
            }
        }
        if (s_getStatsMethod == nullptr)
            return;

        jobject localPlayerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_getInstanceMethod);
        if (env->ExceptionCheck( ) || localPlayerObj == nullptr) {
            env->ExceptionClear( );
            return;
        }

        jobject statsObj = env->CallObjectMethod(localPlayerObj, s_getStatsMethod);
        if (env->ExceptionCheck( ) || statsObj == nullptr) {
            env->ExceptionClear( );
            env->DeleteLocalRef(localPlayerObj);
            return;
        }

        if (s_statsClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/characters/Stats");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(statsObj);
                return;
            }
            s_statsClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_setStatMethod == nullptr) {
            s_setStatMethod = env->GetMethodID(s_statsClass, "set", "(Lzombie/characters/CharacterStat;F)Z");
            if (env->ExceptionCheck( ) || s_setStatMethod == nullptr) {
                env->ExceptionClear( );
                s_setStatMethod = nullptr;
            }
        }
        if (s_setStatMethod == nullptr) {
            env->DeleteLocalRef(statsObj);
            return;
        }

        // Resolver una sola vez los fieldIDs estaticos de CharacterStat.
        if (s_panicField == nullptr) {
            s_panicField = env->GetStaticFieldID(s_charStatClass, "PANIC", "Lzombie/characters/CharacterStat;");
            s_stressField = env->GetStaticFieldID(s_charStatClass, "STRESS", "Lzombie/characters/CharacterStat;");
            s_nicotineField = env->GetStaticFieldID(s_charStatClass, "NICOTINE_WITHDRAWAL", "Lzombie/characters/CharacterStat;");
            s_boredomField = env->GetStaticFieldID(s_charStatClass, "BOREDOM", "Lzombie/characters/CharacterStat;");
            s_unhappinessField = env->GetStaticFieldID(s_charStatClass, "UNHAPPINESS", "Lzombie/characters/CharacterStat;");
            s_intoxicationField = env->GetStaticFieldID(s_charStatClass, "INTOXICATION", "Lzombie/characters/CharacterStat;");
            s_discomfortField = env->GetStaticFieldID(s_charStatClass, "DISCOMFORT", "Lzombie/characters/CharacterStat;");
            s_fatigueField = env->GetStaticFieldID(s_charStatClass, "FATIGUE", "Lzombie/characters/CharacterStat;");
            s_hungerField = env->GetStaticFieldID(s_charStatClass, "HUNGER", "Lzombie/characters/CharacterStat;");
            s_thirstField = env->GetStaticFieldID(s_charStatClass, "THIRST", "Lzombie/characters/CharacterStat;");
            s_painField = env->GetStaticFieldID(s_charStatClass, "PAIN", "Lzombie/characters/CharacterStat;");
            s_wetnessField = env->GetStaticFieldID(s_charStatClass, "WETNESS", "Lzombie/characters/CharacterStat;");
            s_sicknessField = env->GetStaticFieldID(s_charStatClass, "SICKNESS", "Lzombie/characters/CharacterStat;");
            env->ExceptionClear( );
        }

        // Aplicar: stats.set(CharacterStat.X, 0) por cada toggle activo.
        auto setStat = [&](jfieldID field) {
            if (field == nullptr)
                return;
            jobject statObj = env->GetStaticObjectField(s_charStatClass, field);
            if (!env->ExceptionCheck( ) && statObj != nullptr) {
                env->CallBooleanMethod(statsObj, s_setStatMethod, statObj, 0.0f);
                env->ExceptionClear( );
                env->DeleteLocalRef(statObj);
            } else {
                env->ExceptionClear( );
            }
        };

        if (bNoBadMoodlesPanic)
            setStat(s_panicField);
        if (bNoBadMoodlesStress) {
            // El moodle STRESS usa getNicotineStress() = STRESS + NICOTINE_WITHDRAWAL.
            setStat(s_stressField);
            setStat(s_nicotineField);
        }
        if (bNoBadMoodlesBoredom)
            setStat(s_boredomField);
        if (bNoBadMoodlesUnhappiness)
            setStat(s_unhappinessField);
        if (bNoBadMoodlesDrunk)
            setStat(s_intoxicationField);
        if (bNoBadMoodlesDiscomfort)
            setStat(s_discomfortField);
        if (bNoBadMoodlesTired)
            setStat(s_fatigueField);
        if (bNoBadMoodlesHungry)
            setStat(s_hungerField);
        if (bNoBadMoodlesThirsty)
            setStat(s_thirstField);
        if (bNoBadMoodlesPain)
            setStat(s_painField);
        if (bNoBadMoodlesWet)
            setStat(s_wetnessField);
        if (bNoBadMoodlesSick)
            setStat(s_sicknessField);

        env->DeleteLocalRef(statsObj);
        env->DeleteLocalRef(localPlayerObj);
    }

    // Optimal Calories / Weight: mantiene la nutricion del jugador local en valores
    // optimos mientras el toggle este activo. Se llama desde Update() (50ms), que ya
    // tiene el IsoPlayer local resuelto. La nutricion la calcula el cliente; el server
    // solo sincroniza BodyDamage.ZOMBIE_INFECTION => indetectable en MP (mismo patrón
    // que No Bad Moodles).
    void ApplyOptimalNutrition(JNIEnv* env, jclass isoPlayerClass, jobject localPlayerObj) {
        if (env == nullptr || isoPlayerClass == nullptr || localPlayerObj == nullptr)
            return;

        // Early-exit rapido: si ningun toggle esta activo no hacer JNI.
        if (!bOptimalCalories && !bOptimalWeight)
            return;

        JNILocalFrameGuard frameGuard(env);

        static jmethodID s_getNutritionMethod = nullptr;
        static jclass s_nutritionClass = nullptr;
        static jmethodID s_getCaloriesMethod = nullptr;
        static jmethodID s_setCaloriesMethod = nullptr;
        static jmethodID s_getWeightMethod = nullptr;
        static jmethodID s_setWeightMethod = nullptr;

        if (s_getNutritionMethod == nullptr) {
            s_getNutritionMethod = env->GetMethodID(isoPlayerClass, "getNutrition", "()Lzombie/characters/BodyDamage/Nutrition;");
            if (env->ExceptionCheck( ) || s_getNutritionMethod == nullptr) {
                env->ExceptionClear( );
                s_getNutritionMethod = nullptr;
            }
        }
        if (s_getNutritionMethod == nullptr)
            return;

        jobject nutritionObj = env->CallObjectMethod(localPlayerObj, s_getNutritionMethod);
        if (env->ExceptionCheck( ) || nutritionObj == nullptr) {
            env->ExceptionClear( );
            return;
        }

        if (s_nutritionClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/characters/BodyDamage/Nutrition");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(nutritionObj);
                return;
            }
            s_nutritionClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_getCaloriesMethod == nullptr) {
            s_getCaloriesMethod = env->GetMethodID(s_nutritionClass, "getCalories", "()F");
            s_setCaloriesMethod = env->GetMethodID(s_nutritionClass, "setCalories", "(F)V");
            s_getWeightMethod = env->GetMethodID(s_nutritionClass, "getWeight", "()D");
            s_setWeightMethod = env->GetMethodID(s_nutritionClass, "setWeight", "(D)V");
            env->ExceptionClear( );
        }

        // Calorias: setCalories esta clampada [-2200, 3700] en el juego.
        if (bOptimalCalories && s_setCaloriesMethod != nullptr) {
            float cur = env->CallFloatMethod(nutritionObj, s_getCaloriesMethod);
            env->ExceptionClear( );
            if (cur < fOptimalCalories - 1.0f || cur > fOptimalCalories + 1.0f) {
                env->CallVoidMethod(nutritionObj, s_setCaloriesMethod, fOptimalCalories);
                env->ExceptionClear( );
            }
        }

        // Peso: setWeight esta clampado a minimo 35 en el juego.
        if (bOptimalWeight && s_setWeightMethod != nullptr) {
            double cur = env->functions->CallDoubleMethod(env, nutritionObj, s_getWeightMethod);
            env->ExceptionClear( );
            if (cur < fOptimalWeight - 0.5 || cur > fOptimalWeight + 0.5) {
                env->CallVoidMethod(nutritionObj, s_setWeightMethod, (jdouble)fOptimalWeight);
                env->ExceptionClear( );
            }
        }

        env->DeleteLocalRef(nutritionObj);
    }

    // Motor Siempre Encendido: fuerza el estado del motor del vehiculo del jugador
    // local a Running sin pasar por tryStartEngine (salta todos los gates: condicion,
    // combustible, bateria, llave). Ademas repara la condicion de la pieza Engine a 100
    // (elimina el auto-stall en singleplayer). En MP el server es autoritativo para el
    // estado del motor, pero la FISICA del vehiculo se simula en el client y el server
    // la acepta con solo hasAuthorization (sin validar motor/combustible) => el coche
    // se mueve para todos. Indetectable por anticheat automatico.
    void ApplyVehicleAlwaysRun(JNIEnv* env) {
        static bool s_wasOn = false;
        if (!bVehicleAlwaysRun && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        static jclass s_isoPlayerClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jmethodID s_getVehicleMethod = nullptr;
        static jclass s_baseVehicleClass = nullptr;
        static jmethodID s_getPartByIdMethod = nullptr;
        static jmethodID s_setConditionMethod = nullptr;
        static jmethodID s_isEngineRunningMethod = nullptr;
        static jmethodID s_engineDoRunningMethod = nullptr;

        if (s_isoPlayerClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_isoPlayerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_getInstanceMethod == nullptr) {
            s_getInstanceMethod = env->GetStaticMethodID(s_isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
            if (env->ExceptionCheck( ) || s_getInstanceMethod == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
        }

        if (s_getVehicleMethod == nullptr) {
            s_getVehicleMethod = env->GetMethodID(s_isoPlayerClass, "getVehicle", "()Lzombie/vehicles/BaseVehicle;");
            if (env->ExceptionCheck( ) || s_getVehicleMethod == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
        }

        jobject playerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_getInstanceMethod);
        if (env->ExceptionCheck( ) || playerObj == nullptr) {
            env->ExceptionClear( );
            s_wasOn = false;
            return;
        }

        jobject vehicleObj = env->CallObjectMethod(playerObj, s_getVehicleMethod);
        env->DeleteLocalRef(playerObj);
        if (env->ExceptionCheck( ) || vehicleObj == nullptr) {
            env->ExceptionClear( );
            s_wasOn = false;
            return;
        }

        if (s_baseVehicleClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/vehicles/BaseVehicle");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                env->DeleteLocalRef(vehicleObj);
                s_wasOn = false;
                return;
            }
            s_baseVehicleClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_getPartByIdMethod == nullptr) {
            s_getPartByIdMethod = env->GetMethodID(s_baseVehicleClass, "getPartById", "(Ljava/lang/String;)Lzombie/vehicles/VehiclePart;");
            if (env->ExceptionCheck( ) || s_getPartByIdMethod == nullptr) {
                env->ExceptionClear( );
                s_getPartByIdMethod = nullptr;
            }
        }

        if (s_isEngineRunningMethod == nullptr) {
            s_isEngineRunningMethod = env->GetMethodID(s_baseVehicleClass, "isEngineRunning", "()Z");
            if (env->ExceptionCheck( ) || s_isEngineRunningMethod == nullptr) {
                env->ExceptionClear( );
                s_isEngineRunningMethod = nullptr;
            }
        }

        if (s_engineDoRunningMethod == nullptr) {
            s_engineDoRunningMethod = env->GetMethodID(s_baseVehicleClass, "engineDoRunning", "()V");
            if (env->ExceptionCheck( ) || s_engineDoRunningMethod == nullptr) {
                env->ExceptionClear( );
                s_engineDoRunningMethod = nullptr;
            }
        }

        // Reparar la pieza Engine a condicion 100 (elimina auto-stall en SP).
        // getPartById("Engine") -> VehiclePart.setCondition(int)
        if (s_getPartByIdMethod != nullptr) {
            jstring engineStr = env->NewStringUTF("Engine");
            if (!env->ExceptionCheck( ) && engineStr != nullptr) {
                jobject enginePart = env->CallObjectMethod(vehicleObj, s_getPartByIdMethod, engineStr);
                env->DeleteLocalRef(engineStr);
                if (!env->ExceptionCheck( ) && enginePart != nullptr) {
                    if (s_setConditionMethod == nullptr) {
                        jclass vehiclePartClass = env->GetObjectClass(enginePart);
                        if (vehiclePartClass != nullptr) {
                            s_setConditionMethod = env->GetMethodID(vehiclePartClass, "setCondition", "(I)V");
                            env->ExceptionClear( );
                            env->DeleteLocalRef(vehiclePartClass);
                        }
                    }
                    if (s_setConditionMethod != nullptr) {
                        env->CallVoidMethod(enginePart, s_setConditionMethod, 100);
                        env->ExceptionClear( );
                    }
                    env->DeleteLocalRef(enginePart);
                } else {
                    env->ExceptionClear( );
                }
            } else {
                env->ExceptionClear( );
            }
        }

        // Forzar el estado a Running si no lo esta.
        if (s_isEngineRunningMethod != nullptr && s_engineDoRunningMethod != nullptr) {
            jboolean running = env->CallBooleanMethod(vehicleObj, s_isEngineRunningMethod);
            env->ExceptionClear( );
            if (!running) {
                env->CallVoidMethod(vehicleObj, s_engineDoRunningMethod);
                env->ExceptionClear( );
            }
        }

        env->DeleteLocalRef(vehicleObj);

        s_wasOn = bVehicleAlwaysRun;
    }

    // Unlimited Ammo (SP + MP): mantiene el arma de fuego en mano al maximo de
    // municion. En MP ademas envia un SyncItemFieldsPacket forjado al servidor
    // para mantener su copia autoritativa por encima de 0 -> isAmmoExceeded
    // nunca se dispara y onShoot descuenta de un valor ya restaurado.
    // El sync solo ocurre cuando ammo < max (minimo trafico de red).
    void ApplyUnlimitedAmmo(JNIEnv* env)
    {
        static bool s_wasOn = false;
        if (!bUnlimitedAmmo && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        static jclass s_isoPlayerClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jmethodID s_getPrimaryHandItemMethod = nullptr;
        static jmethodID s_isRangedMethod = nullptr;
        static jmethodID s_getCurrentAmmoCountMethod = nullptr;
        static jmethodID s_getMaxAmmoMethod = nullptr;
        static jmethodID s_setCurrentAmmoCountMethod = nullptr;
        static jclass s_gameClientClass = nullptr;
        static jfieldID s_clientField = nullptr;
        static jfieldID s_connectionField = nullptr;
        static jclass s_syncItemFieldsClass = nullptr;
        static jmethodID s_setDataMethod = nullptr;
        static jmethodID s_sendToServerMethod = nullptr;
        static jmethodID s_ctor = nullptr;
        static jobject s_syncItemFieldsEnumObj = nullptr;
        static jclass s_objClass = nullptr;

        // [NO-JAM integrado] Arma jammed siempre disparable + nunca se atasca.
        static jclass s_handWeaponClass = nullptr;
        static jmethodID s_setJammedMethod = nullptr;
        static jmethodID s_setJamGunChanceMethod = nullptr;
        static jmethodID s_getJamGunChanceMethod = nullptr;
        static jmethodID s_getFullTypeWeaponMethod = nullptr;
        static std::unordered_map<std::string, jfloat> s_origJamChance;
        static jobject s_lastWeaponGlobal = nullptr;
        static std::string s_lastWeaponKey = "";

        // Transicion OFF: restaurar jamGunChance original del ultimo arma tocada.
        if (!bUnlimitedAmmo && s_wasOn) {
            if (s_lastWeaponGlobal != nullptr) {
                auto it = s_origJamChance.find(s_lastWeaponKey);
                if (it != s_origJamChance.end() && s_setJamGunChanceMethod != nullptr) {
                    env->CallVoidMethod(s_lastWeaponGlobal, s_setJamGunChanceMethod, it->second);
                    env->ExceptionClear();
                }
                env->DeleteGlobalRef(s_lastWeaponGlobal);
                s_lastWeaponGlobal = nullptr;
            }
            s_origJamChance.clear();
            s_lastWeaponKey = "";
            s_wasOn = false;
            return;
        }

        if (s_isoPlayerClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_isoPlayerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_getInstanceMethod == nullptr) {
            s_getInstanceMethod = env->GetStaticMethodID(s_isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
            if (env->ExceptionCheck( ) || s_getInstanceMethod == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
        }

        if (s_getPrimaryHandItemMethod == nullptr) {
            jclass charClass = FindClassSafe(env, "zombie/characters/IsoGameCharacter");
            if (charClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_getPrimaryHandItemMethod = env->GetMethodID(charClass, "getPrimaryHandItem", "()Lzombie/inventory/InventoryItem;");
            env->DeleteLocalRef(charClass);
            if (env->ExceptionCheck( ) || s_getPrimaryHandItemMethod == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
        }

        jobject playerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_getInstanceMethod);
        if (env->ExceptionCheck( ) || playerObj == nullptr) {
            env->ExceptionClear( );
            s_wasOn = false;
            return;
        }

        jobject weaponObj = env->CallObjectMethod(playerObj, s_getPrimaryHandItemMethod);
        if (env->ExceptionCheck( ) || weaponObj == nullptr) {
            env->ExceptionClear( );
            env->DeleteLocalRef(playerObj);
            s_wasOn = false;
            return;
        }

        // isRanged se reintenta cada frame si no se resolvio (el arma primaria
        // puede no ser un arma de fuego en el momento del primer intento).
        if (s_isRangedMethod == nullptr) {
            jclass weaponClass = env->GetObjectClass(weaponObj);
            if (weaponClass != nullptr) {
                s_isRangedMethod = env->GetMethodID(weaponClass, "isRanged", "()Z");
                env->ExceptionClear( );
                env->DeleteLocalRef(weaponClass);
            }
        }

        jboolean isRanged = s_isRangedMethod != nullptr ? env->CallBooleanMethod(weaponObj, s_isRangedMethod) : (jboolean)0;
        if (env->ExceptionCheck( )) env->ExceptionClear( );

        if (isRanged) {
            jclass weaponClass = env->GetObjectClass(weaponObj);
            if (weaponClass != nullptr) {
                if (s_getCurrentAmmoCountMethod == nullptr) {
                    s_getCurrentAmmoCountMethod = env->GetMethodID(weaponClass, "getCurrentAmmoCount", "()I");
                    env->ExceptionClear( );
                }
                if (s_getMaxAmmoMethod == nullptr) {
                    s_getMaxAmmoMethod = env->GetMethodID(weaponClass, "getMaxAmmo", "()I");
                    env->ExceptionClear( );
                }
                if (s_setCurrentAmmoCountMethod == nullptr) {
                    s_setCurrentAmmoCountMethod = env->GetMethodID(weaponClass, "setCurrentAmmoCount", "(I)V");
                    env->ExceptionClear( );
                }
                env->DeleteLocalRef(weaponClass);
            }

            if (s_getCurrentAmmoCountMethod != nullptr && s_getMaxAmmoMethod != nullptr
                && s_setCurrentAmmoCountMethod != nullptr) {
                jint cur = env->CallIntMethod(weaponObj, s_getCurrentAmmoCountMethod);
                env->ExceptionClear( );
                jint max = env->CallIntMethod(weaponObj, s_getMaxAmmoMethod);
                env->ExceptionClear( );

                if (cur < max) {
                    // 1. Refill local.
                    env->CallVoidMethod(weaponObj, s_setCurrentAmmoCountMethod, max);
                    env->ExceptionClear( );

                    // 2. Sync forjado al servidor (solo MP): SyncItemFieldsPacket con
                    // (player, weapon) -> processServer aplica el ammo sin validacion.
                    if (s_gameClientClass == nullptr) {
                        jclass localClass = FindClassSafe(env, "zombie/network/GameClient");
                        if (localClass != nullptr) {
                            s_gameClientClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                            env->DeleteLocalRef(localClass);
                        }
                    }
                    if (s_gameClientClass != nullptr && s_clientField == nullptr) {
                        s_clientField = env->GetStaticFieldID(s_gameClientClass, "client", "Z");
                        env->ExceptionClear( );
                    }
                    if (s_gameClientClass != nullptr && s_connectionField == nullptr) {
                        s_connectionField = env->GetStaticFieldID(s_gameClientClass, "connection", "Lzombie/core/raknet/UdpConnection;");
                        env->ExceptionClear( );
                    }

                    jboolean isMP = s_clientField != nullptr
                        ? env->functions->GetStaticBooleanField(env, s_gameClientClass, s_clientField) : (jboolean)0;

                    if (isMP && s_connectionField != nullptr) {
                        jobject connObj = env->GetStaticObjectField(s_gameClientClass, s_connectionField);
                        env->ExceptionClear( );

                        if (connObj != nullptr) {
                            if (s_syncItemFieldsClass == nullptr) {
                                jclass localClass = FindClassSafe(env, "zombie/network/packets/SyncItemFieldsPacket");
                                if (localClass != nullptr) {
                                    s_syncItemFieldsClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                                    env->DeleteLocalRef(localClass);
                                }
                            }
                            if (s_syncItemFieldsClass != nullptr && s_setDataMethod == nullptr) {
                                s_setDataMethod = env->GetMethodID(s_syncItemFieldsClass, "setData", "([Ljava/lang/Object;)V");
                                env->ExceptionClear( );
                            }
                            if (s_syncItemFieldsClass != nullptr && s_sendToServerMethod == nullptr) {
                                s_sendToServerMethod = env->GetMethodID(s_syncItemFieldsClass, "sendToServer", "(Lzombie/network/PacketTypes$PacketType;)V");
                                env->ExceptionClear( );
                            }
                            if (s_syncItemFieldsClass != nullptr && s_ctor == nullptr) {
                                s_ctor = env->GetMethodID(s_syncItemFieldsClass, "<init>", "()V");
                                env->ExceptionClear( );
                            }
                            if (s_syncItemFieldsEnumObj == nullptr) {
                                jclass packetTypesClass = FindClassSafe(env, "zombie/network/PacketTypes$PacketType");
                                if (packetTypesClass != nullptr) {
                                    jfieldID enumField = env->GetStaticFieldID(packetTypesClass, "SyncItemFields", "Lzombie/network/PacketTypes$PacketType;");
                                    env->ExceptionClear( );
                                    if (enumField != nullptr) {
                                        jobject enumObj = env->GetStaticObjectField(packetTypesClass, enumField);
                                        env->ExceptionClear( );
                                        if (enumObj != nullptr) {
                                            s_syncItemFieldsEnumObj = env->NewGlobalRef(enumObj);
                                            env->DeleteLocalRef(enumObj);
                                        }
                                    }
                                    env->DeleteLocalRef(packetTypesClass);
                                } else {
                                    env->ExceptionClear( );
                                }
                            }
                            if (s_objClass == nullptr) {
                                jclass localClass = FindClassSafe(env, "java/lang/Object");
                                if (localClass != nullptr) {
                                    s_objClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                                    env->DeleteLocalRef(localClass);
                                }
                            }

                            if (s_syncItemFieldsClass != nullptr && s_setDataMethod != nullptr
                                && s_sendToServerMethod != nullptr && s_ctor != nullptr
                                && s_syncItemFieldsEnumObj != nullptr && s_objClass != nullptr) {
                                // Construir el Object[] { player, weapon } para setData(...).
                                jobjectArray args = env->functions->NewObjectArray(env, 2, s_objClass, nullptr);
                                env->ExceptionClear( );
                                if (args != nullptr) {
                                    env->functions->SetObjectArrayElement(env, args, 0, playerObj);
                                    env->functions->SetObjectArrayElement(env, args, 1, weaponObj);
                                    env->ExceptionClear( );

                                    jobject pktObj = env->functions->NewObjectA(env, s_syncItemFieldsClass, s_ctor, nullptr);
                                    env->ExceptionClear( );
                                    if (pktObj != nullptr) {
                                        env->CallVoidMethod(pktObj, s_setDataMethod, args);
                                        env->ExceptionClear( );
                                        env->CallVoidMethod(pktObj, s_sendToServerMethod, s_syncItemFieldsEnumObj);
                                        env->ExceptionClear( );
                                        env->DeleteLocalRef(pktObj);
                                    }
                                    env->DeleteLocalRef(args);
                                }
                            }
                            env->DeleteLocalRef(connObj);
                        }
                    }
                }
            }

            // [NO-JAM integrado] Arma jammed siempre disparable + nunca se atasca.
            // setJamGunChance(0) corto-circuita checkJam() (HandWeapon.checkJam chance==0
            // -> return false, sin roll) y setJammed(false) desatasca un jam ya existente.
            // Cabalga sobre Unlimited Ammo (sin toggle nuevo). Indetectable: jamGunChance
            // no viaja en SyncHandWeaponFieldsPacket.
            if (bUnlimitedAmmo) {
                if (s_handWeaponClass == nullptr) {
                    jclass localClass = FindClassSafe(env, "zombie/inventory/types/HandWeapon");
                    if (localClass != nullptr) {
                        s_handWeaponClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                        env->DeleteLocalRef(localClass);
                    } else {
                        env->ExceptionClear();
                    }
                }
                if (s_handWeaponClass != nullptr) {
                    if (s_setJammedMethod == nullptr) {
                        s_setJammedMethod = env->GetMethodID(s_handWeaponClass, "setJammed", "(Z)V");
                        s_setJamGunChanceMethod = env->GetMethodID(s_handWeaponClass, "setJamGunChance", "(F)V");
                        s_getJamGunChanceMethod = env->GetMethodID(s_handWeaponClass, "getJamGunChance", "()F");
                        s_getFullTypeWeaponMethod = env->GetMethodID(s_handWeaponClass, "getFullType", "()Ljava/lang/String;");
                        env->ExceptionClear();
                    }
                }

                if (s_setJammedMethod != nullptr && s_setJamGunChanceMethod != nullptr) {
                    std::string weaponKey = "";
                    if (s_getFullTypeWeaponMethod != nullptr) {
                        jstring ftStr = (jstring)env->CallObjectMethod(weaponObj, s_getFullTypeWeaponMethod);
                        if (!env->ExceptionCheck() && ftStr != nullptr) {
                            const char* cFt = env->GetStringUTFChars(ftStr, nullptr);
                            if (cFt != nullptr) {
                                weaponKey = cFt;
                                env->ReleaseStringUTFChars(ftStr, cFt);
                            }
                            env->DeleteLocalRef(ftStr);
                        } else {
                            env->ExceptionClear();
                        }
                    }

                    // Al cambiar de arma en mano, restaurar la anterior antes de cachear la nueva.
                    if (s_lastWeaponGlobal != nullptr && s_lastWeaponKey != weaponKey) {
                        auto it = s_origJamChance.find(s_lastWeaponKey);
                        if (it != s_origJamChance.end()) {
                            env->CallVoidMethod(s_lastWeaponGlobal, s_setJamGunChanceMethod, it->second);
                            env->ExceptionClear();
                        }
                        env->DeleteGlobalRef(s_lastWeaponGlobal);
                        s_lastWeaponGlobal = nullptr;
                        s_lastWeaponKey = "";
                    }

                    // Cachear el original la primera vez que se ve este arma en ON.
                    if (s_origJamChance.find(weaponKey) == s_origJamChance.end()) {
                        jfloat orig = s_getJamGunChanceMethod != nullptr
                            ? env->CallFloatMethod(weaponObj, s_getJamGunChanceMethod) : (jfloat)5.0F;
                        env->ExceptionClear();
                        s_origJamChance[weaponKey] = orig;
                    }

                    // Desatascar + prevenir futuros jams.
                    env->CallVoidMethod(weaponObj, s_setJammedMethod, (jboolean)0);
                    env->ExceptionClear();
                    env->CallVoidMethod(weaponObj, s_setJamGunChanceMethod, (jfloat)0.0F);
                    env->ExceptionClear();

                    if (s_lastWeaponGlobal == nullptr) {
                        s_lastWeaponGlobal = env->NewGlobalRef(weaponObj);
                        env->ExceptionClear();
                    }
                    s_lastWeaponKey = weaponKey;
                }
            }
        }

        env->DeleteLocalRef(weaponObj);
        env->DeleteLocalRef(playerObj);

        s_wasOn = bUnlimitedAmmo;
    }

    // No Recoil (SP + MP): elimina el retroceso de las armas de fuego y maximiza
    // la punteria del arma en mano: setRecoilDelay(0) + setCriticalChance(100) +
    // setAimingTime(0) + setAlwaysKnockdown(true). Se re-aplica cada frame porque el
    // juego re-lee las stats del arma en cada disparo y el arma en mano puede cambiar.
    // Indetectable: el server nunca serializa recoil/criticalChance/knockdown
    // (WeaponHit solo lleva damage/range/hitForce/dir). La transicion OFF restaura
    // los valores originales cacheados por fullType del arma.
    void ApplyNoRecoil(JNIEnv* env) {
        static bool s_wasOn = false;
        if (!bNoRecoil && !s_wasOn)
            return;

        JNILocalFrameGuard frameGuard(env);

        static jclass s_isoPlayerClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jmethodID s_getPrimaryHandItemMethod = nullptr;
        static jclass s_handWeaponClass = nullptr;
        static jmethodID s_setRecoilDelayMethod = nullptr;
        static jmethodID s_getRecoilDelayMethod = nullptr;
        static jmethodID s_setCriticalChanceMethod = nullptr;
        static jmethodID s_getCriticalChanceMethod = nullptr;
        static jmethodID s_setAimingTimeMethod = nullptr;
        static jmethodID s_getAimingTimeMethod = nullptr;
        static jmethodID s_setAlwaysKnockdownMethod = nullptr;
        static jmethodID s_isAlwaysKnockdownMethod = nullptr;
        static jmethodID s_getFullTypeMethod = nullptr;

        struct WeaponStatsOriginal {
            jint recoilDelay;
            jfloat criticalChance;
            jint aimingTime;
            jboolean alwaysKnockdown;
        };
        static std::unordered_map<std::string, WeaponStatsOriginal> s_originals;
        static jobject s_lastWeaponGlobal = nullptr;
        static std::string s_lastWeaponKey = "";

        if (s_isoPlayerClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
            if (localClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_isoPlayerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_getInstanceMethod == nullptr) {
            s_getInstanceMethod = env->GetStaticMethodID(s_isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
            if (env->ExceptionCheck( ) || s_getInstanceMethod == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
        }

        if (s_getPrimaryHandItemMethod == nullptr) {
            jclass charClass = FindClassSafe(env, "zombie/characters/IsoGameCharacter");
            if (charClass == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
            s_getPrimaryHandItemMethod = env->GetMethodID(charClass, "getPrimaryHandItem", "()Lzombie/inventory/InventoryItem;");
            env->DeleteLocalRef(charClass);
            if (env->ExceptionCheck( ) || s_getPrimaryHandItemMethod == nullptr) {
                env->ExceptionClear( );
                s_wasOn = false;
                return;
            }
        }

        // Restaura las stats originales de una instancia de arma desde el cache.
        auto restoreWeapon = [&](jobject weaponObj, const std::string& key) {
            auto it = s_originals.find(key);
            if (it == s_originals.end( ) || weaponObj == nullptr)
                return;
            const WeaponStatsOriginal& orig = it->second;
            if (s_setRecoilDelayMethod != nullptr) {
                env->CallVoidMethod(weaponObj, s_setRecoilDelayMethod, orig.recoilDelay);
                env->ExceptionClear( );
            }
            if (s_setCriticalChanceMethod != nullptr) {
                env->CallVoidMethod(weaponObj, s_setCriticalChanceMethod, orig.criticalChance);
                env->ExceptionClear( );
            }
            if (s_setAimingTimeMethod != nullptr) {
                env->CallVoidMethod(weaponObj, s_setAimingTimeMethod, orig.aimingTime);
                env->ExceptionClear( );
            }
            if (s_setAlwaysKnockdownMethod != nullptr) {
                env->CallVoidMethod(weaponObj, s_setAlwaysKnockdownMethod, orig.alwaysKnockdown);
                env->ExceptionClear( );
            }
        };

        // Transicion OFF: restaurar el arma en mano actual y la ultima tocada.
        if (!bNoRecoil && s_wasOn) {
            jobject playerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_getInstanceMethod);
            if (!env->ExceptionCheck( ) && playerObj != nullptr) {
                jobject weaponObj = env->CallObjectMethod(playerObj, s_getPrimaryHandItemMethod);
                if (!env->ExceptionCheck( )) {
                    if (weaponObj != nullptr) {
                        std::string curKey = "";
                        if (s_getFullTypeMethod != nullptr) {
                            jstring ftStr = (jstring)env->CallObjectMethod(weaponObj, s_getFullTypeMethod);
                            if (!env->ExceptionCheck( ) && ftStr != nullptr) {
                                const char* cFt = env->GetStringUTFChars(ftStr, nullptr);
                                if (cFt != nullptr) {
                                    curKey = cFt;
                                    env->ReleaseStringUTFChars(ftStr, cFt);
                                }
                                env->DeleteLocalRef(ftStr);
                            } else {
                                env->ExceptionClear( );
                            }
                        }
                        restoreWeapon(weaponObj, curKey);
                        env->DeleteLocalRef(weaponObj);
                    } else {
                        env->ExceptionClear( );
                    }
                } else {
                    env->ExceptionClear( );
                }
                env->DeleteLocalRef(playerObj);
            } else {
                env->ExceptionClear( );
            }
            if (s_lastWeaponGlobal != nullptr) {
                restoreWeapon(s_lastWeaponGlobal, s_lastWeaponKey);
                env->DeleteGlobalRef(s_lastWeaponGlobal);
                s_lastWeaponGlobal = nullptr;
            }
            s_lastWeaponKey = "";
            s_originals.clear( );
            s_wasOn = false;
        }

        if (!bNoRecoil)
            return;

        jobject playerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_getInstanceMethod);
        if (env->ExceptionCheck( ) || playerObj == nullptr) {
            env->ExceptionClear( );
            s_wasOn = false;
            return;
        }

        jobject weaponObj = env->CallObjectMethod(playerObj, s_getPrimaryHandItemMethod);
        if (env->ExceptionCheck( ) || weaponObj == nullptr) {
            env->ExceptionClear( );
            env->DeleteLocalRef(playerObj);
            s_wasOn = false;
            return;
        }

        if (s_handWeaponClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/inventory/types/HandWeapon");
            if (localClass != nullptr) {
                s_handWeaponClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
            } else {
                env->ExceptionClear( );
            }
        }

        if (s_handWeaponClass == nullptr || !env->IsInstanceOf(weaponObj, s_handWeaponClass)) {
            env->DeleteLocalRef(weaponObj);
            env->DeleteLocalRef(playerObj);
            s_wasOn = false;
            return;
        }

        // Resolver methodIDs una sola vez (sobre la clase HandWeapon).
        if (s_setRecoilDelayMethod == nullptr) {
            s_setRecoilDelayMethod = env->GetMethodID(s_handWeaponClass, "setRecoilDelay", "(I)V");
            s_getRecoilDelayMethod = env->GetMethodID(s_handWeaponClass, "getRecoilDelay", "()I");
            s_setCriticalChanceMethod = env->GetMethodID(s_handWeaponClass, "setCriticalChance", "(F)V");
            s_getCriticalChanceMethod = env->GetMethodID(s_handWeaponClass, "getCriticalChance", "()F");
            s_setAimingTimeMethod = env->GetMethodID(s_handWeaponClass, "setAimingTime", "(I)V");
            s_getAimingTimeMethod = env->GetMethodID(s_handWeaponClass, "getAimingTime", "()I");
            s_setAlwaysKnockdownMethod = env->GetMethodID(s_handWeaponClass, "setAlwaysKnockdown", "(Z)V");
            s_isAlwaysKnockdownMethod = env->GetMethodID(s_handWeaponClass, "isAlwaysKnockdown", "()Z");
            s_getFullTypeMethod = env->GetMethodID(s_handWeaponClass, "getFullType", "()Ljava/lang/String;");
            env->ExceptionClear( );
        }
        if (s_setRecoilDelayMethod == nullptr || s_setCriticalChanceMethod == nullptr
            || s_setAimingTimeMethod == nullptr || s_setAlwaysKnockdownMethod == nullptr) {
            env->DeleteLocalRef(weaponObj);
            env->DeleteLocalRef(playerObj);
            s_wasOn = false;
            return;
        }

        // Clave del cache: fullType del arma (p.ej. Base.Pistol).
        std::string weaponKey = "";
        if (s_getFullTypeMethod != nullptr) {
            jstring ftStr = (jstring)env->CallObjectMethod(weaponObj, s_getFullTypeMethod);
            if (!env->ExceptionCheck( ) && ftStr != nullptr) {
                const char* cFt = env->GetStringUTFChars(ftStr, nullptr);
                if (cFt != nullptr) {
                    weaponKey = cFt;
                    env->ReleaseStringUTFChars(ftStr, cFt);
                }
                env->DeleteLocalRef(ftStr);
            } else {
                env->ExceptionClear( );
            }
        }

        // Si el jugador cambio de arma, restaurar la anterior antes de cachear la nueva.
        if (s_lastWeaponGlobal != nullptr && s_lastWeaponKey != weaponKey) {
            restoreWeapon(s_lastWeaponGlobal, s_lastWeaponKey);
            env->DeleteGlobalRef(s_lastWeaponGlobal);
            s_lastWeaponGlobal = nullptr;
            s_lastWeaponKey = "";
        }

        // Cachear los originales la primera vez que se ve esta arma en ON.
        if (s_originals.find(weaponKey) == s_originals.end( )) {
            WeaponStatsOriginal orig;
            orig.recoilDelay = env->CallIntMethod(weaponObj, s_getRecoilDelayMethod);
            env->ExceptionClear( );
            orig.criticalChance = env->CallFloatMethod(weaponObj, s_getCriticalChanceMethod);
            env->ExceptionClear( );
            orig.aimingTime = env->CallIntMethod(weaponObj, s_getAimingTimeMethod);
            env->ExceptionClear( );
            orig.alwaysKnockdown = env->CallBooleanMethod(weaponObj, s_isAlwaysKnockdownMethod);
            env->ExceptionClear( );
            s_originals[weaponKey] = orig;
        }

        // Aplicar: sin retroceso + chance critica maxima + aiming instantaneo + siempre derriba.
        // Nota: setRecoilDelay(1) en vez de 0 -> 0 provocaba 0/0=NaN en
        // SwipeStatePlayer.singleShootSpeed (PZMath.max(0.5,NaN)=NaN) y congelaba la
        // animacion del disparo (solo 1 tiro + pose de disparo clavada). Con 1 el
        // singleShootSpeed queda sano y la cadencia es casi instantanea igualmente.
        env->CallVoidMethod(weaponObj, s_setRecoilDelayMethod, 1);
        env->ExceptionClear( );
        env->CallVoidMethod(weaponObj, s_setCriticalChanceMethod, 100.0f);
        env->ExceptionClear( );
        env->CallVoidMethod(weaponObj, s_setAimingTimeMethod, 0);
        env->ExceptionClear( );
        env->CallVoidMethod(weaponObj, s_setAlwaysKnockdownMethod, (jboolean)1);
        env->ExceptionClear( );

        // Guardar global ref del arma actual para restaurarla al cambiar o apagar.
        if (s_lastWeaponGlobal != nullptr) {
            env->DeleteGlobalRef(s_lastWeaponGlobal);
            s_lastWeaponGlobal = nullptr;
        }
        s_lastWeaponGlobal = env->NewGlobalRef(weaponObj);
        s_lastWeaponKey = weaponKey;

        env->DeleteLocalRef(weaponObj);
        env->DeleteLocalRef(playerObj);

        s_wasOn = bNoRecoil;
    }

    // Silencer MP (v0.3.29): silencia para los DEMAS jugadores el sonido de tu
    // arma de fuego en multijugador. Tu propio tiro sigue sonando (el emitter
    // local de IsoPlayer.playRangedWeaponShootSound no pasa por la red).
    //
    // Mecanismo (cancelacion del envio, no forja): PacketTypes.PacketType.send()
    // (PacketTypes.java:705) cancela el paquete si
    //   GameClient.client && connection.isLimitExceeded(this)
    // con connection.cancelPacket() ANTES de endPacket. PacketsCache.
    // isLimitExceeded(packetType) (PacketsCache.java:51) mantiene una lista de
    // timestamps POR TIPO (limits) y devuelve "exceeded" cuando su tamano supera
    // ServerOptions.maxPacketsPerSecond (default 300, rango 100..1000).
    //
    // Este Apply* "bombea" isLimitExceeded(RangedWeaponSound), (LoopedRanged
    // WeaponSound) y (PlayerEmptyShot) cientos de veces (throttle ~700ms) para
    // inflar la lista de timestamps actuales POR ENCIMA del umbral => cuando el
    // juego intenta enviar el paquete de sonido real obtiene "limit exceeded" =>
    // cancelPacket => el paquete nunca sale del cliente => el server nunca lo
    // relayea => nadie mas escucha el disparo. Los zombies no se ven afectados
    // (su atraccion la calcula el server aparte).
    //
    // Indetectable: solo infla un contador cliente anti-flood que el propio
    // juego usa para limitar envios; no forja paquetes ni toca Core.debug. En
    // OFF la lista se vacia sola (~1s) => restauracion automatica sin estado.
    void ApplySilencerMP(JNIEnv* env)
    {
        static bool s_wasOn = false;
        if (!bSilencerMP && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        static jclass s_gameClientClass = nullptr;
        static jfieldID s_clientField = nullptr;
        static jfieldID s_connectionField = nullptr;
        static jclass s_udpConnectionClass = nullptr;
        static jmethodID s_isLimitExceededMethod = nullptr;
        static jclass s_packetTypeClass = nullptr;
        static jobject s_enumRanged = nullptr;
        static jobject s_enumLooped = nullptr;
        static jobject s_enumEmpty = nullptr;
        static jclass s_serverOptionsClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jfieldID s_maxPacketsField = nullptr;
        static jclass s_integerServerOptionClass = nullptr;
        static jmethodID s_getValueMethod = nullptr;
        static std::chrono::steady_clock::time_point s_lastPump = std::chrono::steady_clock::now();

        // GameClient.client + GameClient.connection (static UdpConnection).
        if (s_gameClientClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/network/GameClient");
            if (localClass != nullptr) {
                s_gameClientClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
            } else {
                env->ExceptionClear();
            }
        }
        if (s_gameClientClass == nullptr) {
            s_wasOn = bSilencerMP;
            return;
        }
        if (s_clientField == nullptr) {
            s_clientField = env->GetStaticFieldID(s_gameClientClass, "client", "Z");
            env->ExceptionClear();
        }
        if (s_connectionField == nullptr) {
            s_connectionField = env->GetStaticFieldID(s_gameClientClass, "connection", "Lzombie/core/raknet/UdpConnection;");
            env->ExceptionClear();
        }
        jboolean isMP = s_clientField != nullptr
            ? env->functions->GetStaticBooleanField(env, s_gameClientClass, s_clientField) : (jboolean)0;
        if (!isMP || s_connectionField == nullptr) {
            s_wasOn = bSilencerMP;
            return;
        }

        jobject connObj = env->GetStaticObjectField(s_gameClientClass, s_connectionField);
        env->ExceptionClear();
        if (connObj == nullptr) {
            s_wasOn = bSilencerMP;
            return;
        }

        // isLimitExceeded sobre UdpConnection (hereda el metodo de PacketsCache).
        if (s_udpConnectionClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/core/raknet/UdpConnection");
            if (localClass != nullptr) {
                s_udpConnectionClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
            } else {
                env->ExceptionClear();
            }
        }
        if (s_udpConnectionClass != nullptr && s_isLimitExceededMethod == nullptr) {
            s_isLimitExceededMethod = env->GetMethodID(
                s_udpConnectionClass, "isLimitExceeded",
                "(Lzombie/network/PacketTypes$PacketType;)Z");
            env->ExceptionClear();
        }
        if (s_isLimitExceededMethod == nullptr) {
            env->DeleteLocalRef(connObj);
            s_wasOn = bSilencerMP;
            return;
        }

        // Constantes del enum PacketTypes$PacketType (una por paquete a silenciar).
        if (s_packetTypeClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/network/PacketTypes$PacketType");
            if (localClass != nullptr) {
                s_packetTypeClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
            } else {
                env->ExceptionClear();
            }
        }
        auto loadEnumConst = [&](const char* name, jobject& out) {
            if (out != nullptr || s_packetTypeClass == nullptr)
                return;
            jfieldID f = env->GetStaticFieldID(s_packetTypeClass, name, "Lzombie/network/PacketTypes$PacketType;");
            env->ExceptionClear();
            if (f != nullptr) {
                jobject e = env->GetStaticObjectField(s_packetTypeClass, f);
                env->ExceptionClear();
                if (e != nullptr) {
                    out = env->NewGlobalRef(e);
                    env->DeleteLocalRef(e);
                }
            }
        };
        loadEnumConst("RangedWeaponSound", s_enumRanged);
        loadEnumConst("LoopedRangedWeaponSound", s_enumLooped);
        loadEnumConst("PlayerEmptyShot", s_enumEmpty);

        // Umbral real: ServerOptions.getInstance().maxPacketsPerSecond.getValue()
        // (default 300). Si no se puede leer se usa el default de PZ.
        int threshold = 300;
        if (s_serverOptionsClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/network/ServerOptions");
            if (localClass != nullptr) {
                s_serverOptionsClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
            } else {
                env->ExceptionClear();
            }
        }
        if (s_serverOptionsClass != nullptr && s_getInstanceMethod == nullptr) {
            s_getInstanceMethod = env->GetStaticMethodID(s_serverOptionsClass, "getInstance", "()Lzombie/network/ServerOptions;");
            env->ExceptionClear();
        }
        if (s_serverOptionsClass != nullptr && s_maxPacketsField == nullptr) {
            s_maxPacketsField = env->GetStaticFieldID(s_serverOptionsClass, "maxPacketsPerSecond", "Lzombie/network/ServerOptions$IntegerServerOption;");
            env->ExceptionClear();
        }
        if (s_serverOptionsClass != nullptr && s_getInstanceMethod != nullptr && s_maxPacketsField != nullptr) {
            jobject soObj = env->CallStaticObjectMethod(s_serverOptionsClass, s_getInstanceMethod);
            env->ExceptionClear();
            if (soObj != nullptr) {
                jobject optObj = env->GetObjectField(soObj, s_maxPacketsField);
                env->ExceptionClear();
                env->DeleteLocalRef(soObj);
                if (optObj != nullptr) {
                    if (s_integerServerOptionClass == nullptr) {
                        jclass oc = env->GetObjectClass(optObj);
                        if (oc != nullptr) {
                            s_integerServerOptionClass = static_cast<jclass>(env->NewGlobalRef(oc));
                            env->DeleteLocalRef(oc);
                        }
                    }
                    if (s_integerServerOptionClass != nullptr && s_getValueMethod == nullptr) {
                        s_getValueMethod = env->GetMethodID(s_integerServerOptionClass, "getValue", "()I");
                        env->ExceptionClear();
                    }
                    if (s_getValueMethod != nullptr) {
                        jint v = env->CallIntMethod(optObj, s_getValueMethod);
                        env->ExceptionClear();
                        if (v >= 10)
                            threshold = (int)v;
                    }
                    env->DeleteLocalRef(optObj);
                }
            }
        }

        // Pump con throttle: inflar la lista de limites de los 3 tipos por encima
        // del umbral. El throttle (700ms) garantiza que siempre haya una tanda de
        // timestamps recientes dentro de la ventana de 1s que purga isLimitExceeded.
        int pumpCount = threshold + 20;
        auto now = std::chrono::steady_clock::now();
        auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - s_lastPump).count();
        if (elapsedMs >= 700) {
            s_lastPump = now;
            if (s_enumRanged != nullptr && s_enumLooped != nullptr && s_enumEmpty != nullptr) {
                for (int i = 0; i < pumpCount; i++) {
                    env->CallBooleanMethod(connObj, s_isLimitExceededMethod, s_enumRanged);
                    env->ExceptionClear();
                    env->CallBooleanMethod(connObj, s_isLimitExceededMethod, s_enumLooped);
                    env->ExceptionClear();
                    env->CallBooleanMethod(connObj, s_isLimitExceededMethod, s_enumEmpty);
                    env->ExceptionClear();
                }
            }
        }

        env->DeleteLocalRef(connObj);

        s_wasOn = bSilencerMP;
    }

    // Forja un SyncItemFieldsPacket (player, item) al server para que su copia
    // autoritativa del item tome nuestros valores (condicion/municion/etc.). El
    // server processServer aplica setCondition/setCurrentAmmoCount sin validar
    // (solo clamp a los maximos legitimos del script). Reutilizado por
    // ApplyUnlimitedAmmo y ApplyItemRepair => el estado reparado persiste en el
    // suelo/otros jugadores, no solo en la copia local del cliente.
    void SyncItemFieldsToServer(JNIEnv* env, jobject playerObj, jobject itemObj)
    {
        if (env == nullptr || playerObj == nullptr || itemObj == nullptr)
            return;

        static jclass s_gameClientClass = nullptr;
        static jfieldID s_clientField = nullptr;
        static jfieldID s_connectionField = nullptr;
        static jclass s_syncItemFieldsClass = nullptr;
        static jmethodID s_setDataMethod = nullptr;
        static jmethodID s_sendToServerMethod = nullptr;
        static jmethodID s_ctor = nullptr;
        static jobject s_syncItemFieldsEnumObj = nullptr;
        static jclass s_objClass = nullptr;

        if (s_gameClientClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/network/GameClient");
            if (localClass != nullptr) {
                s_gameClientClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
            }
        }
        if (s_gameClientClass != nullptr && s_clientField == nullptr) {
            s_clientField = env->GetStaticFieldID(s_gameClientClass, "client", "Z");
            env->ExceptionClear( );
        }
        if (s_gameClientClass != nullptr && s_connectionField == nullptr) {
            s_connectionField = env->GetStaticFieldID(s_gameClientClass, "connection", "Lzombie/core/raknet/UdpConnection;");
            env->ExceptionClear( );
        }

        jboolean isMP = s_clientField != nullptr
            ? env->functions->GetStaticBooleanField(env, s_gameClientClass, s_clientField) : (jboolean)0;

        if (!isMP || s_connectionField == nullptr)
            return;

        jobject connObj = env->GetStaticObjectField(s_gameClientClass, s_connectionField);
        env->ExceptionClear( );
        if (connObj == nullptr)
            return;

        if (s_syncItemFieldsClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/network/packets/SyncItemFieldsPacket");
            if (localClass != nullptr) {
                s_syncItemFieldsClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
            }
        }
        if (s_syncItemFieldsClass != nullptr && s_setDataMethod == nullptr) {
            s_setDataMethod = env->GetMethodID(s_syncItemFieldsClass, "setData", "([Ljava/lang/Object;)V");
            env->ExceptionClear( );
        }
        if (s_syncItemFieldsClass != nullptr && s_sendToServerMethod == nullptr) {
            s_sendToServerMethod = env->GetMethodID(s_syncItemFieldsClass, "sendToServer", "(Lzombie/network/PacketTypes$PacketType;)V");
            env->ExceptionClear( );
        }
        if (s_syncItemFieldsClass != nullptr && s_ctor == nullptr) {
            s_ctor = env->GetMethodID(s_syncItemFieldsClass, "<init>", "()V");
            env->ExceptionClear( );
        }
        if (s_syncItemFieldsEnumObj == nullptr) {
            jclass packetTypesClass = FindClassSafe(env, "zombie/network/PacketTypes$PacketType");
            if (packetTypesClass != nullptr) {
                jfieldID enumField = env->GetStaticFieldID(packetTypesClass, "SyncItemFields", "Lzombie/network/PacketTypes$PacketType;");
                env->ExceptionClear( );
                if (enumField != nullptr) {
                    jobject enumObj = env->GetStaticObjectField(packetTypesClass, enumField);
                    env->ExceptionClear( );
                    if (enumObj != nullptr) {
                        s_syncItemFieldsEnumObj = env->NewGlobalRef(enumObj);
                        env->DeleteLocalRef(enumObj);
                    }
                }
                env->DeleteLocalRef(packetTypesClass);
            } else {
                env->ExceptionClear( );
            }
        }
        if (s_objClass == nullptr) {
            jclass localClass = FindClassSafe(env, "java/lang/Object");
            if (localClass != nullptr) {
                s_objClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
            }
        }

        if (s_syncItemFieldsClass != nullptr && s_setDataMethod != nullptr
            && s_sendToServerMethod != nullptr && s_ctor != nullptr
            && s_syncItemFieldsEnumObj != nullptr && s_objClass != nullptr) {
            jobjectArray args = env->functions->NewObjectArray(env, 2, s_objClass, nullptr);
            env->ExceptionClear( );
            if (args != nullptr) {
                env->functions->SetObjectArrayElement(env, args, 0, playerObj);
                env->functions->SetObjectArrayElement(env, args, 1, itemObj);
                env->ExceptionClear( );

                jobject pktObj = env->functions->NewObjectA(env, s_syncItemFieldsClass, s_ctor, nullptr);
                env->ExceptionClear( );
                if (pktObj != nullptr) {
                    env->CallVoidMethod(pktObj, s_setDataMethod, args);
                    env->ExceptionClear( );
                    env->CallVoidMethod(pktObj, s_sendToServerMethod, s_syncItemFieldsEnumObj);
                    env->ExceptionClear( );
                    env->DeleteLocalRef(pktObj);
                }
                env->DeleteLocalRef(args);
            }
        }
        env->DeleteLocalRef(connObj);
    }

    // Unlimited Condition + AutoRepair (v0.3.21, Fase 4): los items del inventario
    // local nunca bajan de condicion maxima y (opcional) se reparan solos (agujeros,
    // sangre, suciedad, mojado, infeccion, reparaciones previas). Se ejecuta con
    // throttling interno de ~1s (iterar el inventario es costoso). En MP envia un
    // SyncItemFieldsPacket forjado por item reparado (solo cuando condition < max)
    // para que la copia autoritativa del server tambien se repare -> el item dropeado
    // al suelo persiste reparado y los demas jugadores lo ven a full. Indetectable:
    // el server no valida condicion (solo clamp a conditionMax).
    void ApplyItemRepair(JNIEnv* env)
    {
        static bool s_wasOn = false;
        if (!bUnlimitedCondition && !bAutoRepairItems && !s_wasOn)
            return;

        JNILocalFrameGuard frameGuard(env);

        // Throttle ~1s: solo escanear el inventario una vez por segundo.
        static std::chrono::steady_clock::time_point lastScan = std::chrono::steady_clock::now( );
        auto now = std::chrono::steady_clock::now( );
        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastScan).count( ) < 1000)
            return;
        lastScan = now;

        static jclass s_isoPlayerClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jmethodID s_getInventoryMethod = nullptr;
        static jclass s_itemContainerClass = nullptr;
        static jmethodID s_getItemsMethod = nullptr;
        static jclass s_arrayListClass = nullptr;
        static jmethodID s_listSizeMethod = nullptr;
        static jmethodID s_listGetMethod = nullptr;
        static jclass s_invItemClass = nullptr;
        static jmethodID s_getConditionMethod = nullptr;
        static jmethodID s_getConditionMaxMethod = nullptr;
        static jmethodID s_setConditionMethod = nullptr;
        static jmethodID s_setHaveBeenRepairedMethod = nullptr;
        static jmethodID s_setWetMethod = nullptr;
        static jmethodID s_setInfectedMethod = nullptr;
        static jmethodID s_getVisualMethod = nullptr;
        static jclass s_itemVisualClass = nullptr;
        static jmethodID s_removeHoleMethod = nullptr;
        static jmethodID s_removeBloodMethod = nullptr;
        static jmethodID s_removeDirtMethod = nullptr;

        auto failSafe = [&]() {
            s_wasOn = false;
        };

        if (s_isoPlayerClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
            if (localClass == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
            s_isoPlayerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_getInstanceMethod == nullptr) {
            s_getInstanceMethod = env->GetStaticMethodID(s_isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
            if (env->ExceptionCheck( ) || s_getInstanceMethod == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
        }

        if (s_getInventoryMethod == nullptr) {
            jclass charClass = FindClassSafe(env, "zombie/characters/IsoGameCharacter");
            if (charClass == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
            s_getInventoryMethod = env->GetMethodID(charClass, "getInventory", "()Lzombie/inventory/ItemContainer;");
            env->DeleteLocalRef(charClass);
            if (env->ExceptionCheck( ) || s_getInventoryMethod == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
        }

        if (s_itemContainerClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/inventory/ItemContainer");
            if (localClass == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
            s_itemContainerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_getItemsMethod == nullptr) {
            s_getItemsMethod = env->GetMethodID(s_itemContainerClass, "getItems", "()Ljava/util/ArrayList;");
            if (env->ExceptionCheck( ) || s_getItemsMethod == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
        }

        if (s_arrayListClass == nullptr) {
            jclass localClass = FindClassSafe(env, "java/util/ArrayList");
            if (localClass == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
            s_arrayListClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_listSizeMethod == nullptr) {
            s_listSizeMethod = env->GetMethodID(s_arrayListClass, "size", "()I");
            if (env->ExceptionCheck( ) || s_listSizeMethod == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
        }

        if (s_listGetMethod == nullptr) {
            s_listGetMethod = env->GetMethodID(s_arrayListClass, "get", "(I)Ljava/lang/Object;");
            if (env->ExceptionCheck( ) || s_listGetMethod == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
        }

        if (s_invItemClass == nullptr) {
            jclass localClass = FindClassSafe(env, "zombie/inventory/InventoryItem");
            if (localClass == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
            s_invItemClass = static_cast<jclass>(env->NewGlobalRef(localClass));
            env->DeleteLocalRef(localClass);
        }

        if (s_getConditionMethod == nullptr) {
            s_getConditionMethod = env->GetMethodID(s_invItemClass, "getCondition", "()I");
            if (env->ExceptionCheck( ) || s_getConditionMethod == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
        }

        if (s_getConditionMaxMethod == nullptr) {
            s_getConditionMaxMethod = env->GetMethodID(s_invItemClass, "getConditionMax", "()I");
            if (env->ExceptionCheck( ) || s_getConditionMaxMethod == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
        }

        if (s_setConditionMethod == nullptr) {
            s_setConditionMethod = env->GetMethodID(s_invItemClass, "setCondition", "(I)V");
            if (env->ExceptionCheck( ) || s_setConditionMethod == nullptr) { env->ExceptionClear( ); failSafe( ); return; }
        }

        if (bAutoRepairItems) {
            if (s_setHaveBeenRepairedMethod == nullptr) {
                s_setHaveBeenRepairedMethod = env->GetMethodID(s_invItemClass, "setHaveBeenRepaired", "(I)V");
                if (env->ExceptionCheck( ) || s_setHaveBeenRepairedMethod == nullptr) { env->ExceptionClear( ); s_setHaveBeenRepairedMethod = nullptr; }
            }
            if (s_setWetMethod == nullptr) {
                s_setWetMethod = env->GetMethodID(s_invItemClass, "setWet", "(Z)V");
                if (env->ExceptionCheck( ) || s_setWetMethod == nullptr) { env->ExceptionClear( ); s_setWetMethod = nullptr; }
            }
            if (s_setInfectedMethod == nullptr) {
                s_setInfectedMethod = env->GetMethodID(s_invItemClass, "setInfected", "(Z)V");
                if (env->ExceptionCheck( ) || s_setInfectedMethod == nullptr) { env->ExceptionClear( ); s_setInfectedMethod = nullptr; }
            }
            if (s_getVisualMethod == nullptr) {
                s_getVisualMethod = env->GetMethodID(s_invItemClass, "getVisual", "()Lzombie/core/skinnedmodel/visual/ItemVisual;");
                if (env->ExceptionCheck( ) || s_getVisualMethod == nullptr) { env->ExceptionClear( ); s_getVisualMethod = nullptr; }
            }
            if (s_itemVisualClass == nullptr && s_getVisualMethod != nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/core/skinnedmodel/visual/ItemVisual");
                if (localClass != nullptr) {
                    s_itemVisualClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                    env->DeleteLocalRef(localClass);
                } else {
                    env->ExceptionClear( );
                }
            }
            if (s_itemVisualClass != nullptr && s_removeHoleMethod == nullptr) {
                s_removeHoleMethod = env->GetMethodID(s_itemVisualClass, "removeHole", "(I)V");
                if (env->ExceptionCheck( ) || s_removeHoleMethod == nullptr) { env->ExceptionClear( ); s_removeHoleMethod = nullptr; }
            }
            if (s_itemVisualClass != nullptr && s_removeBloodMethod == nullptr) {
                s_removeBloodMethod = env->GetMethodID(s_itemVisualClass, "removeBlood", "()V");
                if (env->ExceptionCheck( ) || s_removeBloodMethod == nullptr) { env->ExceptionClear( ); s_removeBloodMethod = nullptr; }
            }
            if (s_itemVisualClass != nullptr && s_removeDirtMethod == nullptr) {
                s_removeDirtMethod = env->GetMethodID(s_itemVisualClass, "removeDirt", "()V");
                if (env->ExceptionCheck( ) || s_removeDirtMethod == nullptr) { env->ExceptionClear( ); s_removeDirtMethod = nullptr; }
            }
        }

        if (s_listSizeMethod == nullptr || s_listGetMethod == nullptr
            || s_getConditionMethod == nullptr || s_getConditionMaxMethod == nullptr
            || s_setConditionMethod == nullptr) {
            failSafe( );
            return;
        }

        jobject playerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_getInstanceMethod);
        if (env->ExceptionCheck( ) || playerObj == nullptr) { env->ExceptionClear( ); failSafe( ); return; }

        jobject inventoryObj = env->CallObjectMethod(playerObj, s_getInventoryMethod);
        if (env->ExceptionCheck( ) || inventoryObj == nullptr) {
            env->ExceptionClear( );
            env->DeleteLocalRef(playerObj);
            failSafe( );
            return;
        }

        jobject itemsListObj = env->CallObjectMethod(inventoryObj, s_getItemsMethod);
        env->DeleteLocalRef(inventoryObj);
        if (env->ExceptionCheck( ) || itemsListObj == nullptr) {
            env->ExceptionClear( );
            env->DeleteLocalRef(playerObj);
            failSafe( );
            return;
        }

        jint listSize = env->CallIntMethod(itemsListObj, s_listSizeMethod);
        if (env->ExceptionCheck( )) env->ExceptionClear( );

        for (jint i = 0; i < listSize; i++) {
            jobject itemObj = env->CallObjectMethod(itemsListObj, s_listGetMethod, i);
            if (env->ExceptionCheck( ) || itemObj == nullptr) {
                env->ExceptionClear( );
                if (itemObj != nullptr) env->DeleteLocalRef(itemObj);
                continue;
            }

            jint cond = env->CallIntMethod(itemObj, s_getConditionMethod);
            if (env->ExceptionCheck( )) { env->ExceptionClear( ); env->DeleteLocalRef(itemObj); continue; }
            jint condMax = env->CallIntMethod(itemObj, s_getConditionMaxMethod);
            if (env->ExceptionCheck( )) { env->ExceptionClear( ); env->DeleteLocalRef(itemObj); continue; }

            bool changed = false;
            if (bUnlimitedCondition && cond < condMax) {
                env->CallVoidMethod(itemObj, s_setConditionMethod, condMax);
                env->ExceptionClear( );
                changed = true;
            }

            if (bAutoRepairItems) {
                if (s_setHaveBeenRepairedMethod != nullptr && cond > 0 && cond < condMax) {
                    env->CallVoidMethod(itemObj, s_setHaveBeenRepairedMethod, 0);
                    env->ExceptionClear( );
                }
                if (s_setWetMethod != nullptr) {
                    env->CallVoidMethod(itemObj, s_setWetMethod, (jboolean)0);
                    env->ExceptionClear( );
                }
                if (s_setInfectedMethod != nullptr) {
                    env->CallVoidMethod(itemObj, s_setInfectedMethod, (jboolean)0);
                    env->ExceptionClear( );
                }
                if (s_getVisualMethod != nullptr && s_itemVisualClass != nullptr) {
                    jobject visualObj = env->CallObjectMethod(itemObj, s_getVisualMethod);
                    if (!env->ExceptionCheck( ) && visualObj != nullptr) {
                        // removeHole por cada body part (MAX.index() = 17 -> 16 partes).
                        for (jint b = 0; b < 17; b++) {
                            if (s_removeHoleMethod != nullptr) {
                                env->CallVoidMethod(visualObj, s_removeHoleMethod, b);
                                env->ExceptionClear( );
                            }
                        }
                        if (s_removeBloodMethod != nullptr) {
                            env->CallVoidMethod(visualObj, s_removeBloodMethod);
                            env->ExceptionClear( );
                        }
                        if (s_removeDirtMethod != nullptr) {
                            env->CallVoidMethod(visualObj, s_removeDirtMethod);
                            env->ExceptionClear( );
                        }
                        env->DeleteLocalRef(visualObj);
                    } else {
                        env->ExceptionClear( );
                    }
                }
            }

            // Sync al server solo si hubo cambio real (minimo trafico de red).
            if (changed) {
                SyncItemFieldsToServer(env, playerObj, itemObj);
            }

            env->DeleteLocalRef(itemObj);
        }

        env->DeleteLocalRef(itemsListObj);
        env->DeleteLocalRef(playerObj);

        s_wasOn = (bUnlimitedCondition || bAutoRepairItems);
    }

    void ApplyRemotePlayerGlow(JNIEnv* env) {
        if (env == nullptr)
            return;

        // Re-aplicar cada frame porque IsoMovingObject.renderlast() limpia el flag
        // despues de renderizar. La silueta se dibuja en un FBO propio (aim_outline_solid)
        // con depthMask=false y se compone sobre la escena => visible a traves de paredes.
        static bool s_wasOn = false;

        if (!bPlayerGlow && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        // Cache de refs globales (una sola vez).
        static jclass s_isoPlayerClass = nullptr;
        static jclass s_isoObjectClass = nullptr;
        static jclass s_gameClientClass = nullptr;
        static jclass s_hashMapClass = nullptr;
        static jclass s_collectionClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jfieldID s_playerMapField = nullptr;
        static jmethodID s_valuesMethod = nullptr;
        static jmethodID s_toArrayMethod = nullptr;
        static jmethodID s_setOutlineHighlightMethod = nullptr;
        static jmethodID s_setOutlineHighlightColMethod = nullptr;

        if (!bPlayerGlow && s_wasOn) {
            // Transicion OFF: limpiar manualmente (el juego tambien lo hace en renderlast).
            if (s_gameClientClass != nullptr && s_playerMapField != nullptr
                && s_valuesMethod != nullptr && s_toArrayMethod != nullptr
                && s_isoObjectClass != nullptr
                && (s_setOutlineHighlightMethod = env->GetMethodID(s_isoObjectClass, "setOutlineHighlight", "(Z)V")) != nullptr) {
                jobject mapObj = env->GetStaticObjectField(s_gameClientClass, s_playerMapField);
                if (mapObj != nullptr) {
                    jobject coll = env->CallObjectMethod(mapObj, s_valuesMethod);
                    if (coll != nullptr) {
                        jobjectArray arr = (jobjectArray)env->CallObjectMethod(coll, s_toArrayMethod);
                        if (arr != nullptr) {
                            jsize n = env->GetArrayLength(arr);
                            for (jsize i = 0; i < n; i++) {
                                jobject obj = env->GetObjectArrayElement(arr, i);
                                if (obj != nullptr) {
                                    env->CallVoidMethod(obj, s_setOutlineHighlightMethod, (jboolean)false);
                                    env->DeleteLocalRef(obj);
                                }
                            }
                            env->DeleteLocalRef(arr);
                        }
                        env->DeleteLocalRef(coll);
                    }
                    env->DeleteLocalRef(mapObj);
                }
            }
            s_wasOn = false;
            return;
        }

        auto resolveClasses = [&]() -> bool {
            if (s_isoPlayerClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_isoPlayerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_isoPlayerClass == nullptr) return false;
            }
            if (s_isoObjectClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/iso/IsoObject");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_isoObjectClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_isoObjectClass == nullptr) return false;
            }
            if (s_gameClientClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/network/GameClient");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_gameClientClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_gameClientClass == nullptr) return false;
            }
            if (s_playerMapField == nullptr) {
                s_playerMapField = env->GetStaticFieldID(s_gameClientClass, "IDToPlayerMap", "Ljava/util/HashMap;");
                if (env->ExceptionCheck() || s_playerMapField == nullptr) { env->ExceptionClear(); s_playerMapField = nullptr; return false; }
            }
            if (s_valuesMethod == nullptr) {
                if (s_hashMapClass == nullptr) {
                    jclass localClass = FindClassSafe(env, "java/util/HashMap");
                    if (localClass == nullptr) { env->ExceptionClear(); return false; }
                    s_hashMapClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                    env->DeleteLocalRef(localClass);
                }
                s_valuesMethod = env->GetMethodID(s_hashMapClass, "values", "()Ljava/util/Collection;");
                if (env->ExceptionCheck() || s_valuesMethod == nullptr) { env->ExceptionClear(); s_valuesMethod = nullptr; return false; }
            }
            if (s_toArrayMethod == nullptr) {
                if (s_collectionClass == nullptr) {
                    jclass localClass = FindClassSafe(env, "java/util/Collection");
                    if (localClass == nullptr) { env->ExceptionClear(); return false; }
                    s_collectionClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                    env->DeleteLocalRef(localClass);
                }
                s_toArrayMethod = env->GetMethodID(s_collectionClass, "toArray", "()[Ljava/lang/Object;");
                if (env->ExceptionCheck() || s_toArrayMethod == nullptr) { env->ExceptionClear(); s_toArrayMethod = nullptr; return false; }
            }
            if (s_getInstanceMethod == nullptr) {
                s_getInstanceMethod = env->GetStaticMethodID(s_isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
                if (env->ExceptionCheck() || s_getInstanceMethod == nullptr) { env->ExceptionClear(); s_getInstanceMethod = nullptr; return false; }
            }
            if (s_setOutlineHighlightMethod == nullptr) {
                s_setOutlineHighlightMethod = env->GetMethodID(s_isoObjectClass, "setOutlineHighlight", "(Z)V");
                if (env->ExceptionCheck() || s_setOutlineHighlightMethod == nullptr) { env->ExceptionClear(); s_setOutlineHighlightMethod = nullptr; return false; }
            }
            if (s_setOutlineHighlightColMethod == nullptr) {
                s_setOutlineHighlightColMethod = env->GetMethodID(s_isoObjectClass, "setOutlineHighlightCol", "(FFFF)V");
                if (env->ExceptionCheck() || s_setOutlineHighlightColMethod == nullptr) { env->ExceptionClear(); s_setOutlineHighlightColMethod = nullptr; return false; }
            }
            return true;
        };

        if (!resolveClasses()) {
            s_wasOn = false;
            return;
        }

        // Local player para excluirlo (no se ve a si mismo con outline).
        jobject localPlayerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_getInstanceMethod);
        if (env->ExceptionCheck() || localPlayerObj == nullptr) {
            env->ExceptionClear();
            s_wasOn = bPlayerGlow;
            return;
        }

        const float glowR = 0.05f;
        const float glowG = 0.75f;
        const float glowB = 1.0f;
        const float glowA = std::clamp(fPlayerGlowAlpha, 0.05f, 1.0f);

        jobject mapObj = env->GetStaticObjectField(s_gameClientClass, s_playerMapField);
        if (mapObj != nullptr) {
            jobject coll = env->CallObjectMethod(mapObj, s_valuesMethod);
            if (coll != nullptr) {
                jobjectArray arr = (jobjectArray)env->CallObjectMethod(coll, s_toArrayMethod);
                if (arr != nullptr) {
                    jsize n = env->GetArrayLength(arr);
                    for (jsize i = 0; i < n; i++) {
                        jobject pObj = env->GetObjectArrayElement(arr, i);
                        if (pObj != nullptr) {
                            // Saltar el jugador local.
                            if (!env->IsSameObject(pObj, localPlayerObj)) {
                                env->CallVoidMethod(pObj, s_setOutlineHighlightMethod, (jboolean)true);
                                env->ExceptionClear();
                                env->CallVoidMethod(pObj, s_setOutlineHighlightColMethod, glowR, glowG, glowB, glowA);
                                env->ExceptionClear();
                            }
                            env->DeleteLocalRef(pObj);
                        }
                    }
                    env->DeleteLocalRef(arr);
                }
                env->DeleteLocalRef(coll);
            }
            env->DeleteLocalRef(mapObj);
        }

        env->DeleteLocalRef(localPlayerObj);
        s_wasOn = bPlayerGlow;
    }

    void ApplyAlwaysDay(JNIEnv* env) {
        if (env == nullptr)
            return;

        static bool s_wasOn = false;

        // Si esta apagado y nunca estuvo encendido: no hacer nada (evita JNI por frame).
        if (!bAlwaysDay && !s_wasOn)
            return;

        // Blindaje: libera todos los local refs de este frame al salir.
        JNILocalFrameGuard frameGuard(env);

        // Cachear clases y field/method IDs como global refs para no buscar cada frame.
        static jclass s_climateManagerClass = nullptr;
        static jclass s_climateFloatClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jfieldID s_dayLightField = nullptr;
        static jfieldID s_nightField = nullptr;
        static jfieldID s_ambientField = nullptr;
        static jmethodID s_setOverrideMethod = nullptr;
        static jmethodID s_setEnableOverrideMethod = nullptr;

        auto resolveClasses = [&]() -> bool {
            if (s_climateManagerClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/iso/weather/ClimateManager");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_climateManagerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_climateManagerClass == nullptr) return false;
            }
            if (s_climateFloatClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/iso/weather/ClimateManager$ClimateFloat");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_climateFloatClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_climateFloatClass == nullptr) return false;
            }
            if (s_getInstanceMethod == nullptr) {
                s_getInstanceMethod = env->GetStaticMethodID(s_climateManagerClass, "getInstance", "()Lzombie/iso/weather/ClimateManager;");
                if (env->ExceptionCheck() || s_getInstanceMethod == nullptr) { env->ExceptionClear(); s_getInstanceMethod = nullptr; return false; }
            }
            if (s_dayLightField == nullptr) {
                s_dayLightField = env->GetFieldID(s_climateManagerClass, "dayLightStrength", "Lzombie/iso/weather/ClimateManager$ClimateFloat;");
                if (env->ExceptionCheck() || s_dayLightField == nullptr) { env->ExceptionClear(); s_dayLightField = nullptr; return false; }
            }
            if (s_nightField == nullptr) {
                s_nightField = env->GetFieldID(s_climateManagerClass, "nightStrength", "Lzombie/iso/weather/ClimateManager$ClimateFloat;");
                if (env->ExceptionCheck() || s_nightField == nullptr) { env->ExceptionClear(); s_nightField = nullptr; return false; }
            }
            if (s_ambientField == nullptr) {
                s_ambientField = env->GetFieldID(s_climateManagerClass, "ambient", "Lzombie/iso/weather/ClimateManager$ClimateFloat;");
                if (env->ExceptionCheck() || s_ambientField == nullptr) { env->ExceptionClear(); s_ambientField = nullptr; return false; }
            }
            if (s_setOverrideMethod == nullptr) {
                s_setOverrideMethod = env->GetMethodID(s_climateFloatClass, "setOverride", "(FF)V");
                if (env->ExceptionCheck() || s_setOverrideMethod == nullptr) { env->ExceptionClear(); s_setOverrideMethod = nullptr; return false; }
            }
            if (s_setEnableOverrideMethod == nullptr) {
                s_setEnableOverrideMethod = env->GetMethodID(s_climateFloatClass, "setEnableOverride", "(Z)V");
                if (env->ExceptionCheck() || s_setEnableOverrideMethod == nullptr) { env->ExceptionClear(); s_setEnableOverrideMethod = nullptr; return false; }
            }
            return true;
        };

        if (!resolveClasses()) {
            s_wasOn = false;
            return;
        }

        jobject climateManagerObj = env->CallStaticObjectMethod(s_climateManagerClass, s_getInstanceMethod);
        if (env->ExceptionCheck() || climateManagerObj == nullptr) {
            env->ExceptionClear();
            s_wasOn = false;
            return;
        }

        jobject dayLightObj = env->GetObjectField(climateManagerObj, s_dayLightField);
        jobject nightObj = env->GetObjectField(climateManagerObj, s_nightField);
        jobject ambientObj = env->GetObjectField(climateManagerObj, s_ambientField);

        if (bAlwaysDay) {
            // Forzar los ClimateFloat: con interpolate=1.0 el calculate() del juego fija
            // finalValue = override, ignorando internalValue (la hora real no se toca).
            if (dayLightObj != nullptr) {
                env->CallVoidMethod(dayLightObj, s_setOverrideMethod, 1.0f, 1.0f);
                env->ExceptionClear();
            }
            if (nightObj != nullptr) {
                env->CallVoidMethod(nightObj, s_setOverrideMethod, 0.0f, 1.0f);
                env->ExceptionClear();
            }
            if (ambientObj != nullptr) {
                env->CallVoidMethod(ambientObj, s_setOverrideMethod, 1.0f, 1.0f);
                env->ExceptionClear();
            }
            s_wasOn = true;
        } else if (s_wasOn) {
            // Transicion OFF: restaurar el clima real (desactiva los overrides forzados).
            if (dayLightObj != nullptr) {
                env->CallVoidMethod(dayLightObj, s_setEnableOverrideMethod, (jboolean)false);
                env->ExceptionClear();
            }
            if (nightObj != nullptr) {
                env->CallVoidMethod(nightObj, s_setEnableOverrideMethod, (jboolean)false);
                env->ExceptionClear();
            }
            if (ambientObj != nullptr) {
                env->CallVoidMethod(ambientObj, s_setEnableOverrideMethod, (jboolean)false);
                env->ExceptionClear();
            }
            s_wasOn = false;
        }

        if (dayLightObj != nullptr) env->DeleteLocalRef(dayLightObj);
        if (nightObj != nullptr) env->DeleteLocalRef(nightObj);
        if (ambientObj != nullptr) env->DeleteLocalRef(ambientObj);
        env->DeleteLocalRef(climateManagerObj);
    }

    // Circulo de Mira (v0.3.23): guarda el centro del circulo (getIsoAimingPosition)
    // e inyecta los IDs de los zombies dentro del radio en BallisticsController
    // ballisticsSpreadData/cached (stride 4, solo el ID en [i*4]) para que el filtro
    // isValidTarget (isSpreadTarget/isCachedSpreadTarget) de processBallisticsTargets
    // (CombatManager:2235) y calculateHitInfoList (:2400) los mantenga en el hitList.
    // Ademas eleva CombatConfig BALLISTICS_CONTROLLER_DISTANCE_THRESHOLD al radio del
    // circulo (gate inicial isHittableBallisticsTarget, CombatManager:2111): sin esto,
    // los zombies del circulo a >2.75 tiles del reticulado ni siquiera serian candidatos.
    // SP: top 9 (maxBallisticsSpreadLocations). MP: top 3 para no activar AttackRateChecker.
    void ApplyAimCircle(JNIEnv* env) {
        if (env == nullptr)
            return;

        static bool s_wasOn = false;
        if (!bAimCircle && !s_wasOn)
            return;

        JNILocalFrameGuard frameGuard(env);

        static jclass s_isoPlayerClass = nullptr;
        static jmethodID s_getInstanceMethod = nullptr;
        static jmethodID s_getBallisticsControllerMethod = nullptr;
        static jclass s_ballisticsClass = nullptr;
        static jmethodID s_getIsoAimingPositionMethod = nullptr;
        static jfieldID s_spreadField = nullptr;
        static jfieldID s_cachedSpreadField = nullptr;
        static jfieldID s_numberOfSpreadField = nullptr;
        static jfieldID s_cachedNumberOfSpreadField = nullptr;
        static jclass s_vec3Class = nullptr;
        static jfieldID s_vecXField = nullptr;
        static jfieldID s_vecYField = nullptr;
        static jfieldID s_vecZField = nullptr;
        static jclass s_combatManagerClass = nullptr;
        static jclass s_combatConfigClass = nullptr;
        static jclass s_combatConfigKeyClass = nullptr;
        static jmethodID s_cmGetInstanceMethod = nullptr;
        static jmethodID s_getCombatConfigMethod = nullptr;
        static jmethodID s_configSetMethod = nullptr;
        static jmethodID s_configGetMethod = nullptr;
        static jfieldID s_thresholdField = nullptr;
        static jclass s_gameClientClass = nullptr;
        static jfieldID s_clientField = nullptr;
        static jmethodID s_isAimingMethod = nullptr;
        static jclass s_reticleClass = nullptr;
        static jmethodID s_reticleGetXAMethod = nullptr;
        static jmethodID s_reticleGetYAMethod = nullptr;
        static jclass s_cameraClass = nullptr;
        static jmethodID s_cameraScreenLeftMethod = nullptr;
        static jmethodID s_cameraScreenTopMethod = nullptr;
        static float s_originalThreshold = 2.75f;

        auto resolveClasses = [&]() -> bool {
            if (s_isoPlayerClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/characters/IsoPlayer");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_isoPlayerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_isoPlayerClass == nullptr) return false;
            }
            if (s_getInstanceMethod == nullptr) {
                s_getInstanceMethod = env->GetStaticMethodID(s_isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
                if (env->ExceptionCheck() || s_getInstanceMethod == nullptr) { env->ExceptionClear(); s_getInstanceMethod = nullptr; return false; }
            }
            if (s_getBallisticsControllerMethod == nullptr) {
                jclass charClass = FindClassSafe(env, "zombie/characters/IsoGameCharacter");
                if (charClass == nullptr) { env->ExceptionClear(); return false; }
                s_getBallisticsControllerMethod = env->GetMethodID(charClass, "getBallisticsController", "()Lzombie/core/physics/BallisticsController;");
                env->DeleteLocalRef(charClass);
                if (env->ExceptionCheck() || s_getBallisticsControllerMethod == nullptr) { env->ExceptionClear(); s_getBallisticsControllerMethod = nullptr; return false; }
            }
            if (s_ballisticsClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/core/physics/BallisticsController");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_ballisticsClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_ballisticsClass == nullptr) return false;
            }
            if (s_getIsoAimingPositionMethod == nullptr) {
                s_getIsoAimingPositionMethod = env->GetMethodID(s_ballisticsClass, "getIsoAimingPosition", "()Lzombie/iso/Vector3;");
                if (env->ExceptionCheck() || s_getIsoAimingPositionMethod == nullptr) { env->ExceptionClear(); s_getIsoAimingPositionMethod = nullptr; return false; }
            }
            if (s_spreadField == nullptr) {
                s_spreadField = env->GetFieldID(s_ballisticsClass, "ballisticsSpreadData", "[F");
                if (env->ExceptionCheck() || s_spreadField == nullptr) { env->ExceptionClear(); s_spreadField = nullptr; return false; }
            }
            if (s_cachedSpreadField == nullptr) {
                s_cachedSpreadField = env->GetFieldID(s_ballisticsClass, "cachedBallisticsSpreadData", "[F");
                if (env->ExceptionCheck() || s_cachedSpreadField == nullptr) { env->ExceptionClear(); s_cachedSpreadField = nullptr; return false; }
            }
            if (s_numberOfSpreadField == nullptr) {
                s_numberOfSpreadField = env->GetFieldID(s_ballisticsClass, "numberOfSpreadData", "I");
                if (env->ExceptionCheck() || s_numberOfSpreadField == nullptr) { env->ExceptionClear(); s_numberOfSpreadField = nullptr; return false; }
            }
            if (s_cachedNumberOfSpreadField == nullptr) {
                s_cachedNumberOfSpreadField = env->GetFieldID(s_ballisticsClass, "cachedNumberOfSpreadData", "I");
                if (env->ExceptionCheck() || s_cachedNumberOfSpreadField == nullptr) { env->ExceptionClear(); s_cachedNumberOfSpreadField = nullptr; return false; }
            }
            if (s_vec3Class == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/iso/Vector3");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_vec3Class = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_vec3Class == nullptr) return false;
            }
            if (s_vecXField == nullptr) {
                s_vecXField = env->GetFieldID(s_vec3Class, "x", "F");
                if (env->ExceptionCheck() || s_vecXField == nullptr) { env->ExceptionClear(); s_vecXField = nullptr; return false; }
            }
            if (s_vecYField == nullptr) {
                s_vecYField = env->GetFieldID(s_vec3Class, "y", "F");
                if (env->ExceptionCheck() || s_vecYField == nullptr) { env->ExceptionClear(); s_vecYField = nullptr; return false; }
            }
            if (s_vecZField == nullptr) {
                s_vecZField = env->GetFieldID(s_vec3Class, "z", "F");
                if (env->ExceptionCheck() || s_vecZField == nullptr) { env->ExceptionClear(); s_vecZField = nullptr; return false; }
            }
            if (s_combatManagerClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/CombatManager");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_combatManagerClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_combatManagerClass == nullptr) return false;
            }
            if (s_cmGetInstanceMethod == nullptr) {
                s_cmGetInstanceMethod = env->GetStaticMethodID(s_combatManagerClass, "getInstance", "()Lzombie/CombatManager;");
                if (env->ExceptionCheck() || s_cmGetInstanceMethod == nullptr) { env->ExceptionClear(); s_cmGetInstanceMethod = nullptr; return false; }
            }
            if (s_getCombatConfigMethod == nullptr) {
                s_getCombatConfigMethod = env->GetMethodID(s_combatManagerClass, "getCombatConfig", "()Lzombie/combat/CombatConfig;");
                if (env->ExceptionCheck() || s_getCombatConfigMethod == nullptr) { env->ExceptionClear(); s_getCombatConfigMethod = nullptr; return false; }
            }
            if (s_combatConfigClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/combat/CombatConfig");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_combatConfigClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_combatConfigClass == nullptr) return false;
            }
            if (s_configSetMethod == nullptr) {
                s_configSetMethod = env->GetMethodID(s_combatConfigClass, "set", "(Lzombie/combat/CombatConfigKey;F)V");
                if (env->ExceptionCheck() || s_configSetMethod == nullptr) { env->ExceptionClear(); s_configSetMethod = nullptr; return false; }
            }
            if (s_configGetMethod == nullptr) {
                s_configGetMethod = env->GetMethodID(s_combatConfigClass, "get", "(Lzombie/combat/CombatConfigKey;)F");
                if (env->ExceptionCheck() || s_configGetMethod == nullptr) { env->ExceptionClear(); s_configGetMethod = nullptr; return false; }
            }
            if (s_combatConfigKeyClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/combat/CombatConfigKey");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_combatConfigKeyClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_combatConfigKeyClass == nullptr) return false;
            }
            if (s_thresholdField == nullptr) {
                s_thresholdField = env->GetStaticFieldID(
                    s_combatConfigKeyClass, "BALLISTICS_CONTROLLER_DISTANCE_THRESHOLD", "Lzombie/combat/CombatConfigKey;"
                );
                if (env->ExceptionCheck() || s_thresholdField == nullptr) { env->ExceptionClear(); s_thresholdField = nullptr; return false; }
            }
            if (s_gameClientClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/network/GameClient");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_gameClientClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_gameClientClass == nullptr) return false;
            }
            if (s_clientField == nullptr) {
                s_clientField = env->GetStaticFieldID(s_gameClientClass, "client", "Z");
                if (env->ExceptionCheck() || s_clientField == nullptr) { env->ExceptionClear(); s_clientField = nullptr; return false; }
            }
            if (s_isAimingMethod == nullptr) {
                s_isAimingMethod = env->GetMethodID(s_isoPlayerClass, "isAiming", "()Z");
                if (env->ExceptionCheck() || s_isAimingMethod == nullptr) { env->ExceptionClear(); s_isAimingMethod = nullptr; return false; }
            }
            if (s_reticleClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/input/AimingReticle");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_reticleClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_reticleClass == nullptr) return false;
            }
            if (s_reticleGetXAMethod == nullptr) {
                s_reticleGetXAMethod = env->GetStaticMethodID(s_reticleClass, "getXA", "(I)I");
                if (env->ExceptionCheck() || s_reticleGetXAMethod == nullptr) { env->ExceptionClear(); s_reticleGetXAMethod = nullptr; return false; }
            }
            if (s_reticleGetYAMethod == nullptr) {
                s_reticleGetYAMethod = env->GetStaticMethodID(s_reticleClass, "getYA", "(I)I");
                if (env->ExceptionCheck() || s_reticleGetYAMethod == nullptr) { env->ExceptionClear(); s_reticleGetYAMethod = nullptr; return false; }
            }
            if (s_cameraClass == nullptr) {
                jclass localClass = FindClassSafe(env, "zombie/iso/IsoCamera");
                if (localClass == nullptr) { env->ExceptionClear(); return false; }
                s_cameraClass = static_cast<jclass>(env->NewGlobalRef(localClass));
                env->DeleteLocalRef(localClass);
                if (s_cameraClass == nullptr) return false;
            }
            if (s_cameraScreenLeftMethod == nullptr) {
                s_cameraScreenLeftMethod = env->GetStaticMethodID(s_cameraClass, "getScreenLeft", "(I)I");
                if (env->ExceptionCheck() || s_cameraScreenLeftMethod == nullptr) { env->ExceptionClear(); s_cameraScreenLeftMethod = nullptr; return false; }
            }
            if (s_cameraScreenTopMethod == nullptr) {
                s_cameraScreenTopMethod = env->GetStaticMethodID(s_cameraClass, "getScreenTop", "(I)I");
                if (env->ExceptionCheck() || s_cameraScreenTopMethod == nullptr) { env->ExceptionClear(); s_cameraScreenTopMethod = nullptr; return false; }
            }
            return true;
        };

        if (!resolveClasses()) {
            s_wasOn = false;
            g_AimCircleCenter.valid = false;
            return;
        }

        jobject playerObj = env->CallStaticObjectMethod(s_isoPlayerClass, s_getInstanceMethod);
        if (env->ExceptionCheck() || playerObj == nullptr) {
            env->ExceptionClear();
            s_wasOn = false;
            g_AimCircleCenter.valid = false;
            g_AimCircleVisible = false;
            return;
        }

        // Estado de apuntado del jugador local (mismo gate de visibilidad que la reticula
        // vanilla, IsoReticle:isAiming). Se captura antes de eliminar playerObj.
        jboolean playerAiming = env->CallBooleanMethod(playerObj, s_isAimingMethod);
        if (env->ExceptionCheck()) { env->ExceptionClear(); playerAiming = 0; }
        bool aiming = (playerAiming != 0);

        // Posicion de la reticula en pantalla: screenLeft/Top + getXA/getYA (IsoReticle:134-137).
        jint rex = s_cameraScreenLeftMethod != nullptr
            ? env->functions->CallStaticIntMethod(env, s_cameraClass, s_cameraScreenLeftMethod, (jint)0) : 0;
        jint rey = s_cameraScreenTopMethod != nullptr
            ? env->functions->CallStaticIntMethod(env, s_cameraClass, s_cameraScreenTopMethod, (jint)0) : 0;
        jint rx = s_reticleGetXAMethod != nullptr
            ? env->functions->CallStaticIntMethod(env, s_reticleClass, s_reticleGetXAMethod, (jint)0) : 0;
        jint ry = s_reticleGetYAMethod != nullptr
            ? env->functions->CallStaticIntMethod(env, s_reticleClass, s_reticleGetYAMethod, (jint)0) : 0;
        env->ExceptionClear();
        g_AimReticleScreenX = (float)(rex + rx);
        g_AimReticleScreenY = (float)(rey + ry);
        g_AimCircleVisible = bAimCircle && aiming;

        jobject ballisticsObj = env->CallObjectMethod(playerObj, s_getBallisticsControllerMethod);
        if (env->ExceptionCheck()) { env->ExceptionClear(); }
        env->DeleteLocalRef(playerObj);

        // Jugador sin BallisticsController (nunca tuvo arma o no inicializado): solo handle OFF.
        if (ballisticsObj == nullptr) {
            if (bAimCircle) {
                s_wasOn = true;
                g_AimCircleCenter.valid = false;
            } else if (s_wasOn) {
                s_wasOn = false;
                g_AimCircleCenter.valid = false;
            }
            return;
        }

        jobject thresholdKey = env->GetStaticObjectField(s_combatConfigKeyClass, s_thresholdField);
        if (env->ExceptionCheck() || thresholdKey == nullptr) {
            env->ExceptionClear();
            env->DeleteLocalRef(ballisticsObj);
            return;
        }

        jobject combatManagerObj = nullptr;
        jobject combatConfigObj = nullptr;
        if (s_cmGetInstanceMethod != nullptr) {
            combatManagerObj = env->CallStaticObjectMethod(s_combatManagerClass, s_cmGetInstanceMethod);
            if (env->ExceptionCheck()) { env->ExceptionClear(); combatManagerObj = nullptr; }
            if (combatManagerObj != nullptr) {
                combatConfigObj = env->CallObjectMethod(combatManagerObj, s_getCombatConfigMethod);
                if (env->ExceptionCheck()) { env->ExceptionClear(); combatConfigObj = nullptr; }
            }
        }

        if (bAimCircle) {
            // Capturar el valor original del threshold una sola vez (default 2.75) para
            // restaurarlo en el OFF sin bajar de lo que el juego/mods tenian configurado.
            if (!s_wasOn && combatConfigObj != nullptr) {
                jfloat cur = env->CallFloatMethod(combatConfigObj, s_configGetMethod, thresholdKey);
                if (env->ExceptionCheck()) { env->ExceptionClear(); }
                else if (cur > 0.0f) s_originalThreshold = cur;
                else s_originalThreshold = 2.75f;
            }

            // Elevar el threshold del gate inicial al radio del circulo (nunca por debajo
            // del original): los zombies del circulo a >2.75 del reticulado entran al hitList.
            if (combatConfigObj != nullptr) {
                float targetThreshold = (std::max)(s_originalThreshold, fAimCircleRadius);
                env->CallVoidMethod(combatConfigObj, s_configSetMethod, thresholdKey, targetThreshold);
                env->ExceptionClear();
            }

            // Centro del circulo desde getIsoAimingPosition (Vector3: x,y,z publicos).
            jobject aimVec = env->CallObjectMethod(ballisticsObj, s_getIsoAimingPositionMethod);
            if (env->ExceptionCheck() || aimVec == nullptr) {
                env->ExceptionClear();
                // Sin centro de mira valido no hay circulo; igual se trata como ON sostenido.
                s_wasOn = true;
                g_AimCircleCenter.valid = false;
                g_AimCircleVisible = false;
            } else {
                float ax = env->GetFloatField(aimVec, s_vecXField);
                float ay = env->GetFloatField(aimVec, s_vecYField);
                float az = env->GetFloatField(aimVec, s_vecZField);
                env->ExceptionClear();
                env->DeleteLocalRef(aimVec);

                g_AimCircleCenter.x = ax;
                g_AimCircleCenter.y = ay;
                g_AimCircleCenter.z = az;
                g_AimCircleCenter.valid = true;

                // Top: MP 3 (AttackRateChecker) / SP maxBallisticsSpreadLocations (9).
                jboolean isMP = (s_clientField != nullptr) ? env->functions->GetStaticBooleanField(env, s_gameClientClass, s_clientField) : false;
                env->ExceptionClear();
                int cap = isMP ? 3 : 9;
                float radiusSq = fAimCircleRadius * fAimCircleRadius;

                std::vector<TargetEntity> ents;
                {
                    std::lock_guard<std::mutex> lock(g_DataMutex);
                    ents = g_Entities;
                }

                // Recolectar zombies vivos dentro del circulo, ordenados por distancia al centro.
                std::vector<const TargetEntity*> circleZombies;
                for (const auto& ent : ents) {
                    if (!ent.isZombie || ent.isDead || ent.javaId == 0)
                        continue;
                    float dx = ent.x - ax;
                    float dy = ent.y - ay;
                    float dz = ent.z - az;
                    float d2 = dx * dx + dy * dy + dz * dz;
                    if (d2 <= radiusSq)
                        circleZombies.push_back(&ent);
                }
                std::sort(circleZombies.begin(), circleZombies.end(), [&](const TargetEntity* a, const TargetEntity* b) {
                    float da = (a->x - ax) * (a->x - ax) + (a->y - ay) * (a->y - ay);
                    float db = (b->x - ax) * (b->x - ax) + (b->y - ay) * (b->y - ay);
                    return da < db;
                });
                if ((int)circleZombies.size() > cap)
                    circleZombies.resize(cap);

                // Layout de ballisticsSpreadData (float[36], stride 4): solo el ID en [i*4]
                // importa para isSpreadTarget. Se escribe x/z/y (z sin escalar, el juego no lo
                // lee para validacion) para no dejar datos basura en el array del juego.
                float buffer[36];
                memset(buffer, 0, sizeof(buffer));
                jint count = (jint)circleZombies.size();
                for (jint i = 0; i < count; i++) {
                    buffer[i * 4 + 0] = (float)circleZombies[i]->javaId;
                    buffer[i * 4 + 1] = circleZombies[i]->x;
                    buffer[i * 4 + 2] = circleZombies[i]->z;
                    buffer[i * 4 + 3] = circleZombies[i]->y;
                }

                jobject spreadArr = env->GetObjectField(ballisticsObj, s_spreadField);
                if (env->ExceptionCheck()) { env->ExceptionClear(); spreadArr = nullptr; }
                if (spreadArr != nullptr) {
                    env->functions->SetFloatArrayRegion(env, reinterpret_cast<jfloatArray>(spreadArr), 0, 36, buffer);
                    env->ExceptionClear();
                    env->DeleteLocalRef(spreadArr);
                }

                jobject cachedSpreadArr = env->GetObjectField(ballisticsObj, s_cachedSpreadField);
                if (env->ExceptionCheck()) { env->ExceptionClear(); cachedSpreadArr = nullptr; }
                if (cachedSpreadArr != nullptr) {
                    env->functions->SetFloatArrayRegion(env, reinterpret_cast<jfloatArray>(cachedSpreadArr), 0, 36, buffer);
                    env->ExceptionClear();
                    env->DeleteLocalRef(cachedSpreadArr);
                }

                if (s_numberOfSpreadField != nullptr) {
                    env->functions->SetIntField(env, ballisticsObj, s_numberOfSpreadField, count);
                    env->ExceptionClear();
                }
                if (s_cachedNumberOfSpreadField != nullptr) {
                    env->functions->SetIntField(env, ballisticsObj, s_cachedNumberOfSpreadField, count);
                    env->ExceptionClear();
                }
            }
            s_wasOn = true;
        } else if (s_wasOn) {
            // OFF: restaurar el threshold original y vaciar los arrays/counts de spread.
            if (combatConfigObj != nullptr) {
                env->CallVoidMethod(combatConfigObj, s_configSetMethod, thresholdKey, s_originalThreshold);
                env->ExceptionClear();
            }
            if (s_numberOfSpreadField != nullptr) {
                env->functions->SetIntField(env, ballisticsObj, s_numberOfSpreadField, 0);
                env->ExceptionClear();
            }
            if (s_cachedNumberOfSpreadField != nullptr) {
                env->functions->SetIntField(env, ballisticsObj, s_cachedNumberOfSpreadField, 0);
                env->ExceptionClear();
            }
            g_AimCircleCenter.valid = false;
            g_AimCircleVisible = false;
            s_wasOn = false;
        }

        if (thresholdKey != nullptr) env->DeleteLocalRef(thresholdKey);
        if (combatConfigObj != nullptr) env->DeleteLocalRef(combatConfigObj);
        if (combatManagerObj != nullptr) env->DeleteLocalRef(combatManagerObj);
        env->DeleteLocalRef(ballisticsObj);
    }

    void RenderAimCircle( ) {
        // Visible solo cuando el toggle esta activo y el jugador esta apuntando
        // (g_AimCircleVisible se captura por frame en ApplyAimCircle via player.isAiming()).
        if (!bAimCircle || !g_AimCircleVisible)
            return;

        ImDrawList* draw = ImGui::GetBackgroundDrawList( );

        // Radio en px = radio en tiles * escala mundo->pantalla (64px/tile a zoom 1).
        // Mismo factor visual que la version proyectada al suelo, para mantener el tamano.
        float invZoom = (1.0f / fZoomFactor) * fESPScreenScale;
        float radiusPx = fAimCircleRadius * 64.0f * invZoom;

        // Centrado en la reticula en pantalla (IsoReticle: getXA + screenLeft).
        ImVec2 center(g_AimReticleScreenX, g_AimReticleScreenY);
        draw->AddCircle(center, radiusPx, ImColor(255, 180, 40, 230), 48, 2.0f);
    }

    void RenderRadar( ) {
        if (!bEnableRadar)
            return;

        // Set the background color to be fully transparent for the window itself
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

        // Estado de colapso: guardamos el tamano que tenia el radar al colapsar para
        // restaurarlo al expandir. Solo se fuerza FirstUseEver (220x240) la primera vez.
        static ImVec2 s_restoredSize(220.0f, 240.0f);
        static bool s_wasMinimized = false;
        static bool s_restoring = false;
        if (bRadarMinimized && !s_wasMinimized) {
            if (ImGuiWindow* cw = ImGui::FindWindowByName("2D Radar"))
                if (cw->Size.x > 20.0f && cw->Size.y > 20.0f)
                    s_restoredSize = cw->Size;
            s_wasMinimized = true;
        } else if (!bRadarMinimized && s_wasMinimized) {
            s_restoring = true;
            s_wasMinimized = false;
        }

        const float gripSize = ImGui::GetFrameHeight( );
        const float kResizeGripZone = 20.0f;

        // Modo colapsado: barrita pequena que solo muestra el grip "≡" (doble clic
        // para expandir, arrastre para mover). Sin hole: el grip debe ser interactivo.
        if (bRadarMinimized) {
            ImGui::SetNextWindowSize(ImVec2(gripSize + 8.0f, gripSize + 8.0f), ImGuiCond_Always);
            ImGuiWindowFlags cflags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoDecoration |
                                      ImGuiWindowFlags_NoResize;
            if (ImGui::Begin("2D Radar", &bEnableRadar, cflags)) {
                ImGuiWindow* win = ImGui::GetCurrentWindow( );
                ImDrawList* draw = ImGui::GetWindowDrawList( );
                ImVec2 gripMin = win->Pos;
                ImVec2 gripMax(gripMin.x + win->Size.x, gripMin.y + win->Size.y);
                draw->AddRectFilled(gripMin, gripMax, ImColor(20, 20, 20, 200), 4.0f);
                const float lw = 8.0f;
                const float ly = win->Size.y * 0.5f;
                for (int i = -1; i <= 1; i++) {
                    float y = gripMin.y + ly + static_cast<float>(i) * 3.0f;
                    float x0 = gripMin.x + (win->Size.x - lw) * 0.5f;
                    draw->AddLine(ImVec2(x0, y), ImVec2(x0 + lw, y), ImColor(220, 220, 220, 200), 1.2f);
                }
                ImGui::SetCursorPos(ImVec2(0.0f, 0.0f));
                ImGui::InvisibleButton("##RadarGripBtn", win->Size);
                if (ImGui::IsItemHovered( ) && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                    bRadarMinimized = false;
                if (ImGui::IsItemActive( ) && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                    ImVec2 delta = ImGui::GetIO( ).MouseDelta;
                    ImVec2 np(win->Pos.x + delta.x, win->Pos.y + delta.y);
                    ImGui::SetWindowPos(np);
                }
            }
            ImGui::End( );
            ImGui::PopStyleColor( );
            return;
        }

        if (s_restoring) {
            ImGui::SetNextWindowSize(s_restoredSize, ImGuiCond_Always);
            s_restoring = false;
        } else {
            ImGui::SetNextWindowSize(ImVec2(220, 240), ImGuiCond_FirstUseEver);
        }
        if (!ImGui::Begin("2D Radar", &bEnableRadar, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoTitleBar)) {
            ImGui::End( );
            ImGui::PopStyleColor( );
            return;
        }

        ImDrawList* draw = ImGui::GetWindowDrawList( );
        ImVec2 winPos = ImGui::GetWindowPos( );
        ImVec2 winSize = ImGui::GetWindowSize( );
        ImGuiWindow* win = ImGui::GetCurrentWindow( );

        // Hit-test hole sobre el cuerpo del radar: clics/scroll pasan al juego.
        // Interactivos: el grip "≡" (esquina superior izquierda) y la esquina
        // inferior derecha (resize grip). Sin barra de titulos: el grip mueve.
        if (winSize.x > gripSize + kResizeGripZone && winSize.y > kResizeGripZone) {
            ImVec2 holePos(winPos.x + gripSize, winPos.y);
            ImVec2 holeSize(winSize.x - gripSize - kResizeGripZone, winSize.y - kResizeGripZone);
            ImGui::SetWindowHitTestHole(ImGui::GetCurrentWindow( ), holePos, holeSize);
        }

        // Grip "≡" en la esquina superior izquierda: arrastrar mueve el radar,
        // doble clic lo colapsa a la barrita (bRadarMinimized).
        {
            ImVec2 gripMin = win->Pos;
            ImVec2 gripMax(gripMin.x + gripSize, gripMin.y + gripSize);
            draw->AddRectFilled(gripMin, gripMax, ImColor(20, 20, 20, 180), 4.0f);
            const float lw = 8.0f;
            const float ly = gripSize * 0.5f;
            for (int i = -1; i <= 1; i++) {
                float y = gripMin.y + ly + static_cast<float>(i) * 3.0f;
                float x0 = gripMin.x + (gripSize - lw) * 0.5f;
                draw->AddLine(ImVec2(x0, y), ImVec2(x0 + lw, y), ImColor(220, 220, 220, 200), 1.2f);
            }
            ImGui::SetCursorPos(ImVec2(0.0f, 0.0f));
            ImGui::InvisibleButton("##RadarGripBtn", ImVec2(gripSize, gripSize));
            if (ImGui::IsItemHovered( ) && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                bRadarMinimized = true;
            if (ImGui::IsItemActive( ) && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                ImVec2 delta = ImGui::GetIO( ).MouseDelta;
                ImVec2 np(win->Pos.x + delta.x, win->Pos.y + delta.y);
                ImGui::SetWindowPos(np);
            }
        }

        float contentTop = winPos.y;
        float contentHeight = winSize.y;
        ImVec2 center = ImVec2(winPos.x + winSize.x * 0.5f, contentTop + contentHeight * 0.5f);
        float radius = (std::min)(winSize.x * 0.45f, contentHeight * 0.45f);

        // Radar global opacity (0..1) scales every element's alpha
        const float op = std::clamp(fRadarOpacity, 0.0f, 1.0f);
        auto A = [op](int alpha) { return static_cast<int>(alpha * op); };

        // Draw radar background circle & grid lines (Made more transparent: alpha 220 -> 140)
        draw->AddCircleFilled(center, radius, ImColor(20, 20, 20, A(140)));
        draw->AddCircle(center, radius, ImColor(200, 40, 40, A(255)), 32, 2.0f);
        draw->AddCircle(center, radius * 0.66f, ImColor(80, 80, 80, A(150)), 32, 1.0f);
        draw->AddCircle(center, radius * 0.33f, ImColor(80, 80, 80, A(150)), 32, 1.0f);

        // Crosshair lines. En modo isometrico los ejes pasan por las etiquetas
        // de la brujula (direcciones iso kX/kY), no por diagonales a 45°.
        if (bRadarIsometric) {
            const float kX = 0.894f, kY = 0.447f;
            draw->AddLine(ImVec2(center.x - kX * radius, center.y - kY * radius), ImVec2(center.x + kX * radius, center.y + kY * radius), ImColor(80, 80, 80, A(180)));
            draw->AddLine(ImVec2(center.x - kX * radius, center.y + kY * radius), ImVec2(center.x + kX * radius, center.y - kY * radius), ImColor(80, 80, 80, A(180)));
        } else {
            draw->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x + radius, center.y), ImColor(80, 80, 80, A(180)));
            draw->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y + radius), ImColor(80, 80, 80, A(180)));
        }

        // Regla de distancia (metros): ticks a lo largo de los dos ejes del crosshair,
        // en los 4 cuadrantes. Conversión: px = t * fRadarScale => t tiles (≈ t metros).
        // Paso adaptativo para no amontonarlas. El valor de cada tick se indica en un
        // único texto anclado a la etiqueta N de la brújula (abajo).
        {
            int paso = 5;
            while (static_cast<float>(paso) * fRadarScale < 14.0f)
                paso *= 2;

            auto drawTick = [&](ImVec2 tp, ImVec2 perp) {
                float tickLen = 2.0f;
                draw->AddLine(ImVec2(tp.x - perp.x * tickLen, tp.y - perp.y * tickLen),
                              ImVec2(tp.x + perp.x * tickLen, tp.y + perp.y * tickLen), ImColor(200, 200, 200, A(200)));
            };

            float rulerMax = radius - 20.0f;
            for (int t = paso; static_cast<float>(t) * fRadarScale < rulerMax; t += paso) {
                float d = static_cast<float>(t) * fRadarScale;
                if (bRadarIsometric) {
                    const float kX = 0.894f, kY = 0.447f;
                    // Eje E-O (mundo X): perpendicular (-kY,kX) — ambos sentidos
                    drawTick(ImVec2(center.x + kX * d, center.y + kY * d), ImVec2(-kY, kX));
                    drawTick(ImVec2(center.x - kX * d, center.y - kY * d), ImVec2(-kY, kX));
                    // Eje N-S (mundo Y): perpendicular (kY,kX) — ambos sentidos
                    drawTick(ImVec2(center.x + kX * d, center.y - kY * d), ImVec2(kY, kX));
                    drawTick(ImVec2(center.x - kX * d, center.y + kY * d), ImVec2(kY, kX));
                } else {
                    // Eje horizontal (E-O): perpendicular vertical — ambos sentidos
                    drawTick(ImVec2(center.x + d, center.y), ImVec2(0.0f, 1.0f));
                    drawTick(ImVec2(center.x - d, center.y), ImVec2(0.0f, 1.0f));
                    // Eje vertical (N-S): perpendicular horizontal — ambos sentidos
                    drawTick(ImVec2(center.x, center.y - d), ImVec2(1.0f, 0.0f));
                    drawTick(ImVec2(center.x, center.y + d), ImVec2(1.0f, 0.0f));
                }
            }

            // Texto único con el valor de cada tick, anclado a la etiqueta N de la brújula.
            float nLabelR = radius - 16.0f;
            float nDirX, nDirY;
            if (bRadarIsometric) {
                nDirX = 0.894f;
                nDirY = -0.447f;
            } else {
                nDirX = 0.0f;
                nDirY = -1.0f;
            }
            ImVec2 nAnchor = ImVec2(center.x + nDirX * nLabelR, center.y + nDirY * nLabelR);
            // Desplazar hacia el centro para no tapar el circulo de la N
            ImVec2 nTextPos = ImVec2(center.x + nDirX * (nLabelR - 24.0f), center.y + nDirY * (nLabelR - 24.0f));
            char lbl[32];
            snprintf(lbl, sizeof(lbl), "1 tick = %dm", paso);
            ImVec2 ts = ImGui::CalcTextSize(lbl);
            ImVec2 boxMin = ImVec2(nTextPos.x - ts.x * 0.5f - 4.0f, nTextPos.y - ts.y * 0.5f - 2.0f);
            ImVec2 boxMax = ImVec2(nTextPos.x + ts.x * 0.5f + 4.0f, nTextPos.y + ts.y * 0.5f + 2.0f);
            draw->AddRectFilled(boxMin, boxMax, ImColor(0, 0, 0, A(190)), 3.0f);
            draw->AddText(ImVec2(nTextPos.x - ts.x * 0.5f, nTextPos.y - ts.y * 0.5f), ImColor(200, 220, 255, A(240)), lbl);
            (void)nAnchor;
        }

        // Brújula del radar: etiquetas N/E/S/O en las posiciones correspondientes.
        // En modo isometrico el norte del mundo cae arriba-derecha (0.894r, -0.447r);
        // en top-down el norte es arriba.
        {
            struct CompassCardinal {
                const char* label;
                float nx, ny; // direccion unitaria en pantalla del radar
            };
            CompassCardinal cards[4];
            if (bRadarIsometric) {
                const float kX = 0.894f, kY = 0.447f;
                cards[0] = { "N",  kX, -kY };
                cards[1] = { "E",  kX,  kY };
                cards[2] = { "S", -kX,  kY };
                cards[3] = { "O", -kX, -kY };
            } else {
                cards[0] = { "N",  0.0f, -1.0f };
                cards[1] = { "E",  1.0f,  0.0f };
                cards[2] = { "S",  0.0f,  1.0f };
                cards[3] = { "O", -1.0f,  0.0f };
            }
            float labelR = radius - 16.0f;
            for (int i = 0; i < 4; i++) {
                ImVec2 lp = ImVec2(center.x + cards[i].nx * labelR, center.y + cards[i].ny * labelR);
                ImVec2 ts = ImGui::CalcTextSize(cards[i].label);
                draw->AddCircleFilled(lp, 10.0f, ImColor(0, 0, 0, A(170)));
                draw->AddText(ImVec2(lp.x - ts.x * 0.5f, lp.y - ts.y * 0.5f), ImColor(180, 220, 255, A(255)), cards[i].label);
            }
        }

        // Draw Local Player dot (Center)
        draw->AddCircleFilled(center, 4.0f, ImColor(255, 255, 255, A(255)));
        draw->AddCircle(center, 6.0f, ImColor(0, 255, 100, A(255)), 12, 1.5f);

        // Copy entities safely
        std::vector<TargetEntity> entitiesCopy;
        PlayerPos localPosCopy;
        {
            std::lock_guard<std::mutex> lock(g_DataMutex);
            entitiesCopy = g_Entities;
            localPosCopy = g_LocalPlayerPos;
        }

        if (localPosCopy.valid) {
            for (const auto& ent : entitiesCopy) {
                float dx = ent.x - localPosCopy.x;
                float dy = ent.y - localPosCopy.y;

                // Map to radar screen coords. En modo isometrico se usa la misma
                // proyeccion del juego (norte arriba-derecha, proporcion 2:1).
                float rx, ry;
                if (bRadarIsometric) {
                    rx = (dx - dy) * fRadarScale;
                    ry = (dx + dy) * (fRadarScale * 0.5f);
                } else {
                    rx = dx * fRadarScale;
                    ry = dy * fRadarScale;
                }

                float distFromCenter = std::sqrt(rx * rx + ry * ry);
                if (distFromCenter > radius - 5.0f) {
                    // Clamp to radar perimeter
                    rx = (rx / distFromCenter) * (radius - 5.0f);
                    ry = (ry / distFromCenter) * (radius - 5.0f);
                }

                ImVec2 dotPos = ImVec2(center.x + rx, center.y + ry);
                ImU32 dotColor = ent.isPlayer ? ImColor(50, 150, 255, A(255)) : (ent.isItem ? ImColor(255, 200, 0, A(255)) : ImColor(240, 50, 50, A(240)));
                float dotSize = ent.isItem ? 2.0f : 3.5f;

                draw->AddCircleFilled(dotPos, dotSize, dotColor);
                if (ent.isPlayer) {
                    std::string drawText = ent.name;
                    if (!ent.equippedWeapon.empty( )) {
                        drawText += " [" + ent.equippedWeapon + "]";
                    }
                    draw->AddText(ImVec2(dotPos.x + 5.0f, dotPos.y - 5.0f), ImColor(200, 230, 255, A(255)), drawText.c_str( ));
                }
            }
        }

        ImGui::End( );
        ImGui::PopStyleColor( );
    }

    void RenderESP( ) {
        if (!bEnableZombieESP && !bEnablePlayerESP && !bEnableItems)
            return;

        ImDrawList* draw = ImGui::GetBackgroundDrawList( );
        ImVec2 screenSize = ImGui::GetIO( ).DisplaySize;

        std::vector<TargetEntity> entitiesCopy;
        std::vector<ContainerItemData> containerItemsCopy;
        PlayerPos localPosCopy;
        {
            std::lock_guard<std::mutex> lock(g_DataMutex);
            entitiesCopy = g_Entities;
            localPosCopy = g_LocalPlayerPos;
            containerItemsCopy = g_ContainerItems;
        }

        if (!localPosCopy.valid)
            return;

        for (const auto& ent : entitiesCopy) {
            if (ent.isZombie && !bEnableZombieESP)
                continue;
            if (ent.isPlayer && !bEnablePlayerESP)
                continue;
            if (ent.isItem && !bEnableItems)
                continue;

            float screenZ = localPosCopy.z;

            // Project world -> window px using the game camera (offsets + zoom)
            float invZoom = (1.0f / fZoomFactor) * fESPScreenScale;
            float wx = (ent.x - ent.y) * 64.0f - g_CameraOffX;
            float wy = (ent.x + ent.y) * 32.0f - (ent.z - screenZ) * 192.0f - g_CameraOffY;

            ImVec2 entScreenPos = ImVec2(wx * invZoom, wy * invZoom);

            if (entScreenPos.x < -50.0f || entScreenPos.x > screenSize.x + 50.0f ||
                entScreenPos.y < -50.0f || entScreenPos.y > screenSize.y + 50.0f)
                continue;

            float boxWidth = (std::max)(16.0f, 32.0f * (1.0f - (ent.distance / fESPMaxDistance) * 0.5f));
            float boxHeight = ent.isItem ? boxWidth : boxWidth * 1.8f;

            ImU32 boxColor = ent.isPlayer ? ImColor(50, 200, 255, 220) : (ent.isItem ? ImColor(255, 200, 0, 220) : ImColor(220, 40, 40, 220));

            ImVec2 boxMin = ImVec2(entScreenPos.x - boxWidth * 0.5f, entScreenPos.y - boxHeight);
            ImVec2 boxMax = ImVec2(entScreenPos.x + boxWidth * 0.5f, entScreenPos.y);

            if (bESPShowBoxes) {
                draw->AddRect(boxMin, boxMax, boxColor, 0.0f, 0, 1.5f);
                draw->AddRect(ImVec2(boxMin.x - 1, boxMin.y - 1), ImVec2(boxMax.x + 1, boxMax.y + 1), ImColor(0, 0, 0, 160), 0.0f, 0, 1.0f);
            }

            if (bESPShowHealth && !ent.isItem) {
                float healthRatio = ent.isPlayer
                    ? ent.health / 100.0f
                    : ent.health / fZombieMaxHealth;
                healthRatio = std::clamp(healthRatio, 0.0f, 1.0f);

                ImU32 healthColor = ImColor::HSV(healthRatio * 0.33f, 0.85f, 0.95f);
                float barY = boxMin.y - 5.0f;
                draw->AddRectFilled(ImVec2(boxMin.x, barY), ImVec2(boxMax.x, barY + 3.0f), ImColor(0, 0, 0, 180));
                draw->AddRectFilled(ImVec2(boxMin.x, barY), ImVec2(boxMin.x + boxWidth * healthRatio, barY + 3.0f), healthColor);
            }

            if (bESPShowDistance) {
                char distText[128];
                if (ent.isPlayer && !ent.equippedWeapon.empty( )) {
                    snprintf(distText, sizeof(distText), "%s [%s] [%.1fm]", ent.name.c_str( ), ent.equippedWeapon.c_str( ), ent.distance);
                } else {
                    snprintf(distText, sizeof(distText), "%s [%.1fm]", ent.name.c_str( ), ent.distance);
                }
                draw->AddText(ImVec2(boxMin.x, boxMax.y + 2.0f), ImColor(255, 255, 255, 230), distText);
            }
        }

        if (bEnableItems) {
            for (const auto& cItem : containerItemsCopy) {
                float screenZ = localPosCopy.z;

                float invZoom = (1.0f / fZoomFactor) * fESPScreenScale;
                float wx = (cItem.x - cItem.y) * 64.0f - g_CameraOffX;
                float wy = (cItem.x + cItem.y) * 32.0f - (cItem.z - screenZ) * 192.0f - g_CameraOffY;

                ImVec2 entScreenPos = ImVec2(wx * invZoom, wy * invZoom);

                if (entScreenPos.x < -50.0f || entScreenPos.x > screenSize.x + 50.0f ||
                    entScreenPos.y < -50.0f || entScreenPos.y > screenSize.y + 50.0f)
                    continue;

                float boxWidth = 16.0f;
                float boxHeight = 16.0f;

                ImU32 boxColor = ImColor(255, 200, 0, 220);

                ImVec2 boxMin = ImVec2(entScreenPos.x - boxWidth * 0.5f, entScreenPos.y - boxHeight);
                ImVec2 boxMax = ImVec2(entScreenPos.x + boxWidth * 0.5f, entScreenPos.y);

                if (bESPShowBoxes) {
                    draw->AddRect(boxMin, boxMax, boxColor, 0.0f, 0, 1.5f);
                    draw->AddRect(ImVec2(boxMin.x - 1, boxMin.y - 1), ImVec2(boxMax.x + 1, boxMax.y + 1), ImColor(0, 0, 0, 160), 0.0f, 0, 1.0f);
                }

                if (bESPShowDistance) {
                    char distText[64];
                    snprintf(distText, sizeof(distText), "[Cont] %s", cItem.itemName.c_str( ));
                    draw->AddText(ImVec2(boxMin.x, boxMax.y + 2.0f), ImColor(255, 255, 255, 230), distText);
                }
            }
        }
    }

    void RenderOverlay( ) {
        if (!g_DevMode || !bEnableHUDOverlay)
            return;

        PlayerPos localPosCopy;
        std::vector<TargetEntity> entitiesCopy;
        std::vector<ContainerItemData> containerItemsCopy;
        std::vector<WorldMapPlayerData> mapPlayersCopy;
        {
            std::lock_guard<std::mutex> lock(g_DataMutex);
            localPosCopy = g_LocalPlayerPos;
            entitiesCopy = g_Entities;
            containerItemsCopy = g_ContainerItems;
            // Con "Show Map Players ALL" / "Show All On Map" activos leemos el cache
            // persistente (sobrevive a la purga de 5s del juego), no g_MapPlayers.
            if (bShowMapPlayersAll || bShowAllOnMap) {
                mapPlayersCopy.reserve(g_MapPlayerCache.size( ));
                for (const auto& kv : g_MapPlayerCache) {
                    const auto& e = kv.second;
                    WorldMapPlayerData mp;
                    mp.name = e.name;
                    mp.x = e.x;
                    mp.y = e.y;
                    mp.onlineID = e.onlineID;
                    mp.invisible = e.invisible;
                    mp.disguised = e.disguised;
                    mapPlayersCopy.push_back(mp);
                }
            } else {
                mapPlayersCopy = g_MapPlayers;
            }
        }

        ImGui::SetNextWindowPos(ImVec2(15.0f, 15.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowBgAlpha(0.85f);

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                                 ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoFocusOnAppearing |
                                 ImGuiWindowFlags_NoNav;

        if (ImGui::Begin("##KryptopzHUDOverlay", nullptr, flags)) {
            ImGui::TextColored(ImVec4(0.82f, 0.16f, 0.14f, 1.0f), "Kryptopz HUD");
            ImGui::Separator( );

            if (bShowLocalCoords) {
                if (localPosCopy.valid) {
                    ImGui::Text("Local Pos: X: %.1f  Y: %.1f  Z: %.1f", localPosCopy.x, localPosCopy.y, localPosCopy.z);
                } else {
                    ImGui::TextDisabled("Local Pos: Waiting for player spawn...");
                }
            }

            if (bShowNearbyPlayersList) {
                std::vector<TargetEntity> nearbyPlayers;
                for (const auto& ent : entitiesCopy) {
                    if (ent.isPlayer) {
                        nearbyPlayers.push_back(ent);
                    }
                }

                ImGui::Spacing( );
                ImGui::Text("Nearby Players (%d):", (int)nearbyPlayers.size( ));

                if (nearbyPlayers.empty( )) {
                    ImGui::TextDisabled("  No players nearby");
                } else {
                    for (const auto& player : nearbyPlayers) {
                        std::string pName = player.name;
                        if (!player.equippedWeapon.empty( )) {
                            pName += " [" + player.equippedWeapon + "]";
                        }
                        ImGui::TextColored(ImVec4(0.2f, 0.8f, 1.0f, 1.0f), "  * %s", pName.c_str( ));
                        ImGui::SameLine( );
                        ImGui::TextDisabled("(%.1fm) [X:%.1f, Y:%.1f, Z:%.1f]", player.distance, player.x, player.y, player.z);
                    }
                }
            }

            if (bShowMapPlayersList) {
                ImGui::Spacing( );
                ImGui::TextColored(ImVec4(0.6f, 0.9f, 0.4f, 1.0f), "Map Players (%s) (%d):", bShowMapPlayersAll ? "AllConnected" : "WorldMapRemotePlayers", (int)mapPlayersCopy.size( ));

                if (mapPlayersCopy.empty( )) {
                    ImGui::TextDisabled("  No remote players on map");
                } else {
                    for (const auto& mp : mapPlayersCopy) {
                        std::string pName = mp.name.empty( ) ? "???" : mp.name;
                        if (mp.invisible) {
                            pName += " [INVIS]";
                        }
                        if (mp.disguised) {
                            pName += " [DISC]";
                        }
                        ImGui::TextColored(ImVec4(0.4f, 0.9f, 1.0f, 1.0f), "  * %s", pName.c_str( ));
                        ImGui::SameLine( );
                        ImGui::TextDisabled("(ID:%d) [X:%.1f, Y:%.1f]", (int)mp.onlineID, mp.x, mp.y);
                    }
                }
            }

            if (bShowNearbyZombiesList) {
                std::vector<TargetEntity> nearbyZombies;
                for (const auto& ent : entitiesCopy) {
                    if (ent.isZombie) {
                        nearbyZombies.push_back(ent);
                    }
                }

                ImGui::Spacing( );
                ImGui::Text("Nearby Zombies (%d):", (int)nearbyZombies.size( ));

                if (nearbyZombies.empty( )) {
                    ImGui::TextDisabled("  No zombies nearby");
                } else {
                    int maxDisplay = (std::min)((int)nearbyZombies.size( ), 5);
                    for (int i = 0; i < maxDisplay; i++) {
                        const auto& z = nearbyZombies[i];
                        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "  * Zombie #%d", i + 1);
                        ImGui::SameLine( );
                        ImGui::TextDisabled("(%.1fm) [X:%.1f, Y:%.1f, Z:%.1f]", z.distance, z.x, z.y, z.z);
                    }
                    if ((int)nearbyZombies.size( ) > 5) {
                        ImGui::TextDisabled("  ... and %d more zombies", (int)nearbyZombies.size( ) - 5);
                    }
                }
            }

            if (bShowJNIDebug) {
                ImGui::Spacing( );
                ImGui::Separator( );
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "[Debug Status]");
                ImGui::Text("  JVM Hook: %s [0x%llX]", g_JNIDebug.jvmHooked ? "OK" : "FAIL", (unsigned long long)g_JNIDebug.jvmAddr);
                ImGui::Text("  JNI Attach: %s [0x%llX]", g_JNIDebug.jniAttached ? "OK" : "DETACHED", (unsigned long long)g_JNIDebug.jniAddr);
                ImGui::Text("  IsoPlayer: %s", g_JNIDebug.playerInstanceValid ? "OK (Loaded)" : "Searching...");
                ImGui::Text("  World Cell: %s", g_JNIDebug.currentCellValid ? "OK (Loaded)" : "Searching...");
                ImGui::Text("  Cell Objects: %d (Objects), %d (Zombies)", g_JNIDebug.objectListSize, g_JNIDebug.zombieListSize);
                ImGui::Text("  Nearby Filtered: %d Zombies, %d Players", g_JNIDebug.zombieCount, g_JNIDebug.playerCount);
                if (g_JNIDebug.criticalHitCheatOn) {
                    const char* criticalState = g_JNIDebug.criticalHitActive ? "OK (isCriticalHit = true)" : "FAIL (isCriticalHit = false)";
                    ImGui::TextColored(g_JNIDebug.criticalHitActive ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f) : ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "  Always Headshot: %s", criticalState);
                } else {
                    ImGui::TextDisabled("  Always Headshot: OFF");
                }
                if (ESPRadar::bAlwaysHit) {
                    const char* hitState = g_JNIDebug.alwaysHitActive ? "OK (getValue = true)" : "FAIL (getValue = false)";
                    ImGui::TextColored(g_JNIDebug.alwaysHitActive ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f) : ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "  Always Hit: %s", hitState);
                } else {
                    ImGui::TextDisabled("  Always Hit: OFF");
                }
                if (ESPRadar::bFullBright) {
                    const char* brightState = g_JNIDebug.fullBrightActive ? "OK (getValue = true)" : "FAIL (getValue = false)";
                    ImGui::TextColored(g_JNIDebug.fullBrightActive ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f) : ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "  Full Bright: %s", brightState);
                } else {
                    ImGui::TextDisabled("  Full Bright: OFF");
                }
                if (!g_JNIDebug.lastException.empty( )) {
                    ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "  Last Ex: %s", g_JNIDebug.lastException.c_str( ));
                }
                ImGui::Text("  FPS: %.1f", ImGui::GetIO( ).Framerate);

                // Telemetria anti-fuga: si la memoria privada o el heap crecen de forma
                // lineal continua, hay una fuga residual de refs/heap (el fix v0.3.12 la
                // elimina). Se muestra en MB.
                if (g_JNIDebug.procPrivateBytes > 0 || g_JNIDebug.jvmHeapUsed > 0) {
                    ImGui::Spacing( );
                    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "[Mem/Refs]");
                    ImGui::Text("  Proc Private: %.1f MB (peak %.1f MB)",
                        g_JNIDebug.procPrivateBytes / (1024.0 * 1024.0),
                        g_JNIDebug.procPrivateBytesPeak / (1024.0 * 1024.0));
                    ImGui::Text("  JVM Heap: %.1f / %.1f MB (used/total)",
                        g_JNIDebug.jvmHeapUsed / (1024.0 * 1024.0),
                        g_JNIDebug.jvmHeapTotal / (1024.0 * 1024.0));
                }

                ImGui::Spacing( );
                ImGui::TextColored(ImVec4(0.4f, 0.9f, 1.0f, 1.0f), "[Container Items (%d)]", (int)containerItemsCopy.size( ));
                if (ImGui::TreeNode("View Items...")) {
                    for (const auto& citem : containerItemsCopy) {
                        ImGui::Text("  - %s (%.1fm)", citem.itemName.c_str( ), citem.distance);
                    }
                    ImGui::TreePop( );
                }
            }
        }
        ImGui::End( );
    }

    void RenderItemsWindow( ) {
        if (!bShowItemsWindow)
            return;

        std::vector<ContainerItemData> containerItemsCopy;
        {
            std::lock_guard<std::mutex> lock(g_DataMutex);
            containerItemsCopy = g_ContainerItems;
        }

        ImGuiViewport* vp = ImGui::GetMainViewport( );
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - 15.0f, vp->WorkPos.y + 15.0f), ImGuiCond_FirstUseEver, ImVec2(1.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 4.0f));

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                                 ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoFocusOnAppearing |
                                 ImGuiWindowFlags_NoNav |
                                 ImGuiWindowFlags_NoBackground |
                                 ImGuiWindowFlags_NoScrollbar |
                                 ImGuiWindowFlags_NoScrollWithMouse;

        // Al maximizar la ventana permite scroll interno solo si la lista es enorme.
        if (bItemsWindowExpanded)
            flags &= ~(ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        // En modo expandido limita el tamano para que el scroll interno funcione
        // (sin esto AlwaysAutoResize haria la ventana mas grande que la pantalla).
        if (bItemsWindowExpanded) {
            ImVec2 maxSz(vp->WorkSize.x * 0.5f, vp->WorkSize.y * 0.8f);
            ImGui::SetNextWindowSizeConstraints(ImVec2(120.0f, 40.0f), maxSz);
        }

        if (ImGui::Begin("##NearbyItemsWindow", nullptr, flags)) {
            ImGuiWindow* win = ImGui::GetCurrentWindow( );

            // Hit-test hole sobre el cuerpo (la lista de items): los clics y el
            // scroll pasan al juego. Solo el grip (esquina superior izquierda)
            // queda interactivo. En modo expandido NO se aplica el hole para que
            // el scroll interno de la lista funcione (estado temporal y explicito).
            const float gripSize = ImGui::GetFrameHeight( );
            if (!bItemsWindowExpanded) {
                ImVec2 holePos(win->Pos.x + gripSize, win->Pos.y);
                ImVec2 holeSize(win->Size.x - gripSize, win->Size.y);
                if (holeSize.x > 0.0f && holeSize.y > 0.0f)
                    ImGui::SetWindowHitTestHole(win, holePos, holeSize);
            }

            ImGui::PushID("##ItemsGrip");

            // Grip de arrastre: pequeño cuadrito en la esquina superior izquierda
            // con icono "≡" (3 líneas). Permite mover la ventana y, con doble clic,
            // alternar entre lista compacta y expandida.
            ImVec2 gripMin = win->Pos;
            ImVec2 gripMax(gripMin.x + gripSize, gripMin.y + gripSize);
            ImDrawList* draw = ImGui::GetWindowDrawList( );
            draw->AddRectFilled(gripMin, gripMax, ImColor(20, 20, 20, 180), 4.0f);
            const float lw = 8.0f;
            const float ly = gripSize * 0.5f;
            for (int i = -1; i <= 1; i++) {
                float y = gripMin.y + ly + static_cast<float>(i) * 3.0f;
                float x0 = gripMin.x + (gripSize - lw) * 0.5f;
                draw->AddLine(ImVec2(x0, y), ImVec2(x0 + lw, y), ImColor(220, 220, 220, 200), 1.2f);
            }

            ImGui::SetCursorPos(ImVec2(0.0f, 0.0f));
            ImGui::InvisibleButton("##ItemsGripBtn", ImVec2(gripSize, gripSize));
            if (ImGui::IsItemHovered( ) && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                bItemsWindowExpanded = !bItemsWindowExpanded;
            if (ImGui::IsItemActive( ) && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                ImVec2 delta = ImGui::GetIO( ).MouseDelta;
                ImVec2 np(win->Pos.x + delta.x, win->Pos.y + delta.y);
                ImGui::SetWindowPos(np);
            }
            ImGui::PopID( );

            // Título al lado del grip
            ImGui::SameLine( );
            ImGui::TextColored(ImVec4(0.82f, 0.16f, 0.14f, 1.0f), "Nearby Items (%d)", (int)containerItemsCopy.size( ));

            // Modo expandido: muestra todos los items; modo compacto: primeros 8.
            const int kCompactMax = 8;
            const int visible = (std::min)((int)containerItemsCopy.size( ), bItemsWindowExpanded ? (int)containerItemsCopy.size( ) : kCompactMax);

            if (!containerItemsCopy.empty( )) {
                const int columns = 2;
                const int rows = (int)std::ceil((double)visible / (double)columns);

                if (ImGui::BeginTable("##itemsTable", columns, ImGuiTableFlags_NoPadInnerX | ImGuiTableFlags_NoPadOuterX)) {
                    for (int r = 0; r < rows; r++) {
                        ImGui::TableNextRow( );

                        ImGui::TableSetColumnIndex(0);
                        if (r < (int)containerItemsCopy.size( )) {
                            ImGui::Text("  - %s", containerItemsCopy[r].itemName.c_str( ));
                            ImGui::SameLine( );
                            ImGui::TextDisabled("(%.1fm)", containerItemsCopy[r].distance);
                        }

                        ImGui::TableSetColumnIndex(1);
                        int idx = r + rows;
                        if (idx < (int)containerItemsCopy.size( ) && idx < visible) {
                            ImGui::Text("  - %s", containerItemsCopy[idx].itemName.c_str( ));
                            ImGui::SameLine( );
                            ImGui::TextDisabled("(%.1fm)", containerItemsCopy[idx].distance);
                        }
                    }
                    ImGui::EndTable( );
                }

                // Aviso de lista recortada en modo compacto
                if (!bItemsWindowExpanded && (int)containerItemsCopy.size( ) > kCompactMax) {
                    ImGui::TextDisabled("  +%d mas (doble clic en el grip para expandir)", (int)containerItemsCopy.size( ) - kCompactMax);
                }
            } else {
                ImGui::TextDisabled("  No items nearby");
            }
        }
        ImGui::End( );

        ImGui::PopStyleVar( );
    }

    // Brújula en pantalla: proyecta los puntos cardinales (N/E/S/O) alrededor del
    // jugador local usando la misma proyección iso del ESP, de modo que las marcas
    // quedan ancladas al mundo y permiten dar instrucciones de dirección ("están al norte").
} // namespace ESPRadar
