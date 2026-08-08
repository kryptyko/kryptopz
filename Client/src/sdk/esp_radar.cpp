#include "esp_radar.hpp"
#include "../dependencies/imgui/imgui.h"
#include "globals.hpp"
#include "kryptopz_java.hpp"
#include "kryptopz_sdk.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>

namespace ESPRadar {

    static std::chrono::steady_clock::time_point g_LastUpdate = std::chrono::steady_clock::now( );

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

        // Always Headshot cheat: force critical hit on local player via JNI
        if (bAlwaysHeadshot) {
            jmethodID setCriticalHitMethod = env->GetMethodID(isoPlayerClass, "setCriticalHit", "(Z)V");
            if (!checkException("GetMethodID setCriticalHit") && setCriticalHitMethod != nullptr) {
                env->CallVoidMethod(localPlayerObj, setCriticalHitMethod, (jboolean)1);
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
                                        jmethodID zIsDead = env->GetMethodID(isoZombieClass, "isDead", "()Z");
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

                                                float dx = zx - px;
                                                float dy = zy - py;
                                                float dist = std::sqrt(dx * dx + dy * dy);

                                                if (dist <= fESPMaxDistance) {
                                                    TargetEntity ent;
                                                    ent.x = zx;
                                                    ent.y = zy;
                                                    ent.z = zz;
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
                                        jmethodID zIsDead = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "isDead", "()Z") : nullptr;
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
                                            jmethodID zIsDead = (isoZombieClass != nullptr) ? env->GetMethodID(isoZombieClass, "isDead", "()Z") : nullptr;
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
                                                    jmethodID getUsernameMethod = env->GetMethodID(isoPlayerClass, "getUsername", "()Ljava/lang/String;");
                                                    checkException("GetMethodID IsoPlayer getters");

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

                                                        if (dist <= fESPMaxDistance) {
                                                            TargetEntity ent;
                                                            ent.x = plx;
                                                            ent.y = ply;
                                                            ent.z = plz;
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

                        // Fetch World Items from Grid Squares (Throttled to 1 per second)
                        static std::vector<TargetEntity> cachedItems;
                        static std::vector<ContainerItemData> cachedContainerItems;
                        static std::chrono::steady_clock::time_point lastItemScan = std::chrono::steady_clock::now( );

                        if (bEnableItems) {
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

                                                                if (ent.category.empty( ) || IsCategoryEnabled(ent.category)) {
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
                                                                                    if (cData.category.empty( ) || IsCategoryEnabled(cData.category)) {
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

    void RenderRadar( ) {
        if (!bEnableRadar)
            return;

        // Set the background color to be fully transparent for the window itself
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

        ImGui::SetNextWindowSize(ImVec2(220, 240), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("2D Radar", &bEnableRadar, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            ImGui::End( );
            ImGui::PopStyleColor( );
            return;
        }

        ImDrawList* draw = ImGui::GetWindowDrawList( );
        ImVec2 winPos = ImGui::GetWindowPos( );
        ImVec2 winSize = ImGui::GetWindowSize( );

        float contentTop = winPos.y + ImGui::GetFrameHeight( );
        float contentHeight = winSize.y - ImGui::GetFrameHeight( );
        ImVec2 center = ImVec2(winPos.x + winSize.x * 0.5f, contentTop + contentHeight * 0.5f);
        float radius = (std::min)(winSize.x * 0.45f, contentHeight * 0.45f);

        // Draw radar background circle & grid lines (Made more transparent: alpha 220 -> 140)
        draw->AddCircleFilled(center, radius, ImColor(20, 20, 20, 140));
        draw->AddCircle(center, radius, ImColor(200, 40, 40, 255), 32, 2.0f);
        draw->AddCircle(center, radius * 0.66f, ImColor(80, 80, 80, 150), 32, 1.0f);
        draw->AddCircle(center, radius * 0.33f, ImColor(80, 80, 80, 150), 32, 1.0f);

        // Crosshair lines
        draw->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x + radius, center.y), ImColor(80, 80, 80, 180));
        draw->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y + radius), ImColor(80, 80, 80, 180));

        // Draw Local Player dot (Center)
        draw->AddCircleFilled(center, 4.0f, ImColor(255, 255, 255, 255));
        draw->AddCircle(center, 6.0f, ImColor(0, 255, 100, 255), 12, 1.5f);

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

                // Map to radar screen coords
                float rx = dx * fRadarScale;
                float ry = dy * fRadarScale;

                float distFromCenter = std::sqrt(rx * rx + ry * ry);
                if (distFromCenter > radius - 5.0f) {
                    // Clamp to radar perimeter
                    rx = (rx / distFromCenter) * (radius - 5.0f);
                    ry = (ry / distFromCenter) * (radius - 5.0f);
                }

                ImVec2 dotPos = ImVec2(center.x + rx, center.y + ry);
                ImU32 dotColor = ent.isPlayer ? ImColor(50, 150, 255, 255) : (ent.isItem ? ImColor(255, 200, 0, 255) : ImColor(240, 50, 50, 240));
                float dotSize = ent.isItem ? 2.0f : 3.5f;

                draw->AddCircleFilled(dotPos, dotSize, dotColor);
                if (ent.isPlayer) {
                    std::string drawText = ent.name;
                    if (!ent.equippedWeapon.empty( )) {
                        drawText += " [" + ent.equippedWeapon + "]";
                    }
                    draw->AddText(ImVec2(dotPos.x + 5.0f, dotPos.y - 5.0f), ImColor(200, 230, 255, 255), drawText.c_str( ));
                }
            }
        }

        // Radar Controls
        ImGui::SetCursorPos(ImVec2(10, winSize.y - 25));
        ImGui::SetNextItemWidth(winSize.x - 20);
        ImGui::SliderFloat("##Zoom", &fRadarScale, 1.0f, 8.0f, "Zoom: %.1fx");

        ImGui::End( );
        ImGui::PopStyleColor( );
    }

    void RenderESP( ) {
        if (!bEnableZombieESP && !bEnablePlayerESP && !bEnableItems)
            return;

        ImDrawList* draw = ImGui::GetBackgroundDrawList( );
        ImVec2 screenSize = ImGui::GetIO( ).DisplaySize;
        ImVec2 screenCenter = ImVec2(screenSize.x * 0.5f, screenSize.y * 0.5f);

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

            float dx = ent.x - localPosCopy.x;
            float dy = ent.y - localPosCopy.y;
            float dz = ent.z - localPosCopy.z;

            // Project Isometric coordinates to screen-space delta
            float screenDx = (dx - dy) * 32.0f * fZoomFactor;
            float screenDy = (dx + dy) * 16.0f * fZoomFactor - (dz * 32.0f * fZoomFactor);

            ImVec2 entScreenPos = ImVec2(screenCenter.x + screenDx, screenCenter.y + screenDy);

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
                float dx = cItem.x - localPosCopy.x;
                float dy = cItem.y - localPosCopy.y;
                float dz = cItem.z - localPosCopy.z;

                float screenDx = (dx - dy) * 32.0f * fZoomFactor;
                float screenDy = (dx + dy) * 16.0f * fZoomFactor - (dz * 32.0f * fZoomFactor);

                ImVec2 entScreenPos = ImVec2(screenCenter.x + screenDx, screenCenter.y + screenDy);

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
        if (!bEnableHUDOverlay)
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
            mapPlayersCopy = g_MapPlayers;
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
                ImGui::TextColored(ImVec4(0.6f, 0.9f, 0.4f, 1.0f), "Map Players (WorldMapRemotePlayers) (%d):", (int)mapPlayersCopy.size( ));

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
                if (!g_JNIDebug.lastException.empty( )) {
                    ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "  Last Ex: %s", g_JNIDebug.lastException.c_str( ));
                }
                ImGui::Text("  FPS: %.1f", ImGui::GetIO( ).Framerate);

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
} // namespace ESPRadar
