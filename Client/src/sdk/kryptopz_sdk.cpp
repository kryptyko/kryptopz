#pragma warning(disable: 4793)
#include "kryptopz_sdk.hpp"

#include "globals.hpp"
#include "kryptopz_java.hpp"

#include <vector>
#include <jni.h>
#include <format>
#include <map>
#include "../console/color.hpp"

using namespace std;
using namespace KryptopzJava;

bool KryptopzSDK::Bindings::JavaCheck()
{
    // JAVA Checks. pJNI es global pero JNIEnv es por hilo: refrescarlo al env del
    // hilo ACTUAL en cada llamada (GetEnv, o AttachCurrentThread si es la primera
    // vez en este hilo). Evita usar el pJNI colgante del hilo de inyeccion que ya
    // termino (UB / corrupcion del JVM en SetCheatDirect desde el hilo de render).
    if (pJVM == nullptr)
        return false;

    JNIEnv* env = nullptr;
    if (pJVM->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_8) == JNI_OK) {
        pJNI = env;
        return true;
    }
    if (pJVM->AttachCurrentThread(reinterpret_cast<void**>(&env), nullptr) == JNI_OK) {
        pJNI = env;
        return true;
    }
    return false;
}


bool KryptopzSDK::Bindings::Player::AttachJVM()
{
    return KryptopzSDK::Bindings::JavaCheck();
}


jobject GetLocalPlayerInstance(JNIEnv* env, jclass isoPlayerClass) {
    if (env == nullptr || isoPlayerClass == nullptr)
        return nullptr;

    jmethodID hasInstanceMethodId = env->GetStaticMethodID(isoPlayerClass, "hasInstance", "()Z");
    if (env->ExceptionCheck()) env->ExceptionClear();

    if (hasInstanceMethodId != nullptr) {
        jboolean playerHasInstance = env->CallStaticBooleanMethod(isoPlayerClass, hasInstanceMethodId);
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (!playerHasInstance) {
            return nullptr;
        }
    }

    jmethodID getInstanceMethodId = env->GetStaticMethodID(isoPlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
    if (env->ExceptionCheck()) env->ExceptionClear();

    if (getInstanceMethodId != nullptr) {
        jobject playerInstance = env->CallStaticObjectMethod(isoPlayerClass, getInstanceMethodId);
        if (env->ExceptionCheck()) env->ExceptionClear();
        return playerInstance;
    }

    return nullptr;
}

// Call Boolean Method 
void KryptopzSDK::Bindings::Player::CallMethod(const char* MethodName, bool Value)
{
    try {
        KryptopzSDK::Bindings::JavaCheck();
        jclass PlayerClass = FindClass("IsoPlayer");
        if (PlayerClass == nullptr) {
            PlayerClass = pJNI->FindClass("zombie/characters/IsoPlayer");
        }

        jobject PlayerInstance = GetLocalPlayerInstance(pJNI, PlayerClass);
        if (PlayerInstance == nullptr) {
            std::cout << dye::red("[-]") << " Failed to get <playerInstance>\n";
            return;
        }

        const jmethodID MethodID = pJNI->GetMethodID(PlayerClass, MethodName, "(Z)V");
        if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
        std::cout << dye::blue("[?]") << " MethodID ->" << MethodID << "\n";

        if (MethodID != nullptr) {
            pJNI->CallVoidMethod(PlayerInstance, MethodID, Value);
            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
        }

        pJNI->DeleteLocalRef(PlayerInstance);
    } catch (...) {
        std::cout << dye::red("[-]") << " Player::CallMethod Failed.\n";
    }
}

void KryptopzSDK::Bindings::Player::SetCheatDirect(const char* cheatTypeName, bool enable)
{
    try {
        KryptopzSDK::Bindings::JavaCheck();
        jclass isoPlayerClass = FindClass("IsoPlayer");
        if (isoPlayerClass == nullptr) {
            isoPlayerClass = pJNI->FindClass("zombie/characters/IsoPlayer");
        }
        if (isoPlayerClass == nullptr) return;

        jobject playerInstance = GetLocalPlayerInstance(pJNI, isoPlayerClass);
        if (playerInstance == nullptr) return;

        jclass isoGameCharacterClass = pJNI->FindClass("zombie/characters/IsoGameCharacter");
        if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
        if (isoGameCharacterClass == nullptr) {
            isoGameCharacterClass = isoPlayerClass;
        }

        // 1. Get PlayerCheats object from IsoGameCharacter.cheats field
        jfieldID cheatsFieldId = pJNI->GetFieldID(isoGameCharacterClass, "cheats", "Lzombie/characters/PlayerCheats;");
        if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
        if (cheatsFieldId == nullptr) {
            cheatsFieldId = pJNI->GetFieldID(isoPlayerClass, "cheats", "Lzombie/characters/PlayerCheats;");
            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
        }

        if (cheatsFieldId != nullptr) {
            jobject playerCheatsObj = pJNI->GetObjectField(playerInstance, cheatsFieldId);
            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();

            if (playerCheatsObj != nullptr) {
                // 2. Get EnumSet from PlayerCheats.cheats field
                jclass playerCheatsClass = pJNI->FindClass("zombie/characters/PlayerCheats");
                if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();

                if (playerCheatsClass != nullptr) {
                    jfieldID enumSetFieldId = pJNI->GetFieldID(playerCheatsClass, "cheats", "Ljava/util/EnumSet;");
                    if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();

                    if (enumSetFieldId != nullptr) {
                        jobject enumSetObj = pJNI->GetObjectField(playerCheatsObj, enumSetFieldId);
                        if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();

                        if (enumSetObj != nullptr) {
                            // 3. Get CheatType enum value
                            jclass cheatTypeClass = pJNI->FindClass("zombie/characters/CheatType");
                            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();

                            if (cheatTypeClass != nullptr) {
                                jfieldID cheatTypeFieldId = pJNI->GetStaticFieldID(cheatTypeClass, cheatTypeName, "Lzombie/characters/CheatType;");
                                if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();

                                if (cheatTypeFieldId != nullptr) {
                                    jobject cheatTypeEnum = pJNI->GetStaticObjectField(cheatTypeClass, cheatTypeFieldId);
                                    if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();

                                    if (cheatTypeEnum != nullptr) {
                                        // 4. Add or remove from EnumSet
                                        jclass enumSetClass = pJNI->FindClass("java/util/EnumSet");
                                        if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();

                                        if (enumSetClass != nullptr) {
                                            const char* methodName = enable ? "add" : "remove";
                                            jmethodID actionMethodId = pJNI->GetMethodID(enumSetClass, methodName, "(Ljava/lang/Object;)Z");
                                            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();

                                            if (actionMethodId != nullptr) {
                                                pJNI->CallBooleanMethod(enumSetObj, actionMethodId, cheatTypeEnum);
                                                if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
                                                std::cout << dye::green("[+] ") << cheatTypeName << (enable ? " enabled directly in EnumSet.\n" : " disabled directly in EnumSet.\n");
                                            }
                                            pJNI->DeleteLocalRef(enumSetClass);
                                        }
                                        pJNI->DeleteLocalRef(cheatTypeEnum);
                                    }
                                }
                                pJNI->DeleteLocalRef(cheatTypeClass);
                            }
                            pJNI->DeleteLocalRef(enumSetObj);
                        }
                    }
                    pJNI->DeleteLocalRef(playerCheatsClass);
                }
                pJNI->DeleteLocalRef(playerCheatsObj);
            }
        }

        pJNI->DeleteLocalRef(playerInstance);
    } catch (...) {
        std::cout << dye::red("[-]") << " Player::SetCheatDirect Failed.\n";
    }
}

void KryptopzSDK::Bindings::Player::SetUnlimitedCarry(bool Value)
{
    // 1. Direct EnumSet modification for Build 42 PlayerCheats
    SetCheatDirect("UNLIMITED_CARRY", Value);

    // 2. Direct maxWeightDelta & Inventory maxWeight
    try {
        KryptopzSDK::Bindings::JavaCheck();
        jclass PlayerClass = FindClass("IsoPlayer");
        if (PlayerClass == nullptr) {
            PlayerClass = pJNI->FindClass("zombie/characters/IsoPlayer");
        }
        jobject PlayerInstance = GetLocalPlayerInstance(pJNI, PlayerClass);
        if (PlayerInstance != nullptr) {
            // Direct maxWeightBase & maxWeightDelta in IsoPlayer / IsoGameCharacter
            jfieldID maxWeightBaseField = pJNI->GetFieldID(PlayerClass, "maxWeightBase", "I");
            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
            if (maxWeightBaseField != nullptr) {
                pJNI->functions->SetIntField(pJNI, PlayerInstance, maxWeightBaseField, Value ? 10000 : 8);
            }

            jfieldID maxWeightDeltaField = pJNI->GetFieldID(PlayerClass, "maxWeightDelta", "F");
            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
            if (maxWeightDeltaField != nullptr) {
                pJNI->SetFloatField(PlayerInstance, maxWeightDeltaField, Value ? 10000.0f : 0.0f);
            }

            // Modify inventory container
            jmethodID getInvMethod = pJNI->GetMethodID(PlayerClass, "getInventory", "()Lzombie/inventory/ItemContainer;");
            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
            if (getInvMethod != nullptr) {
                jobject invObj = pJNI->CallObjectMethod(PlayerInstance, getInvMethod);
                if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
                if (invObj != nullptr) {
                    jclass invClass = pJNI->FindClass("zombie/inventory/ItemContainer");
                    if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
                    if (invClass != nullptr) {
                        jmethodID setMaxWeightMethod = pJNI->GetMethodID(invClass, "setMaxWeight", "(I)V");
                        if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
                        if (setMaxWeightMethod != nullptr) {
                            pJNI->CallVoidMethod(invObj, setMaxWeightMethod, Value ? 10000 : 8);
                            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
                        }

                        jfieldID bCapacityField = pJNI->GetFieldID(invClass, "bCapacityUnlimited", "Z");
                        if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
                        if (bCapacityField != nullptr) {
                            pJNI->SetBooleanField(invObj, bCapacityField, static_cast<jboolean>(Value));
                            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
                        }

                        pJNI->DeleteLocalRef(invClass);
                    }
                    pJNI->DeleteLocalRef(invObj);
                }
            }
            pJNI->DeleteLocalRef(PlayerInstance);
        }
    } catch (...) {}
}

// Call String Method
void KryptopzSDK::Bindings::Player::CallMethod(const char* MethodName, const char * Value) {
    try {
        KryptopzSDK::Bindings::JavaCheck();
        jclass PlayerClass = FindClass("IsoPlayer");
        if (PlayerClass == nullptr) {
            PlayerClass = pJNI->functions->FindClass(pJNI, "zombie/characters/IsoPlayer");
        }
        
        jobject PlayerInstance = FindInstance("LocalPlayer");
        if (PlayerInstance == nullptr) {
            jmethodID GetLocalPlayer = pJNI->GetStaticMethodID(PlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
            PlayerInstance = pJNI->CallStaticObjectMethod(PlayerClass, GetLocalPlayer);
            if (PlayerInstance == nullptr) {
                std::cout << dye::red("[-]") << " Failed to get <playerInstance>\n";
                return;
            }
            Instances["LocalPlayer"] = PlayerInstance;
        }

        const jmethodID MethodID = pJNI->GetMethodID(PlayerClass, MethodName, "(Ljava/lang/String;)V");
        std::cout << dye::blue("[?]") << " MethodID ->" << MethodID << "\n";

        const jstring StringValue = pJNI->NewStringUTF(Value);

        if (MethodID != nullptr)
            pJNI->CallVoidMethod(PlayerInstance, MethodID, StringValue);
    } catch (...) {
        std::cout << dye::red("[-]") << " Player::CallMethod Failed.\n";
    }
}

void KryptopzSDK::Bindings::Player::Test() {
    JavaCheck();
    std::cout << dye::green("Test");
    jclass PlayerClass = FindClass("IsoPlayer");
    jobject playerInstance = Instances.find("LocalPlayer")->second;
    jmethodID getUsernameMethodId = pJNI->GetMethodID(PlayerClass, "getUsername", "()Ljava/lang/String;");
    jstring usernameJString = static_cast<jstring>(pJNI->CallObjectMethod(playerInstance, getUsernameMethodId));
    const char* usernameCStr = pJNI->GetStringUTFChars(usernameJString, nullptr);
    std::cout << std::format("[?] Player name -> {}\n", usernameCStr);
}

void KryptopzSDK::Bindings::Player::JavaDebug() {
    JavaCheck();

    Game::UpdateGameState();
    std::cout << dye::light_blue("[?] ") << dye::light_purple(GAME_STATE) << "\n";
    
    /*jclass Core = pJNI->FindClass("zombie/core/Core");
    //std::cout << dye::light_blue("[?]") << " Core -> " << dye::on_yellow(Core) << "\n";

    jmethodID getCoreInstance = pJNI->GetStaticMethodID(Core, "getInstance", "()Lzombie/core/Core;");
    //std::cout << dye::light_blue("[?]") << " getCoreInstance -> " << dye::on_yellow(getCoreInstance) << "\n";

    jobject oCore = pJNI->CallStaticObjectMethod(Core, getCoreInstance);
    //std::cout << dye::light_blue("[?]") << " oCore -> " << dye::on_yellow(oCore) << "\n";

    jmethodID getGameMode = pJNI->GetMethodID(Core, "getGameMode", "()Ljava/lang/String;");
    const char* GameMode = pJNI->GetStringUTFChars(static_cast<jstring>(pJNI->CallObjectMethod(Core, getGameMode)), nullptr);
    std::cout << dye::light_blue("[?]") << std::format(" GameMode -> {}\n", GameMode);*/
}

/*void KryptopzSDK::Bindings::Player::GetInventoryItems()
{
    JavaCheck();
    jmethodID GetInvItems = Methods.find("getItems")->second;
    
    jclass ItemContainerClass = FindClass("ItemContainer");
    if (ItemContainerClass == nullptr)
        return;
    
    jobject LocalPlayerInventory = Instances.find("LocalPlayerInventory")->second;

    jobject ItemsList = KryptopzJava::Call<jobject>(LocalPlayerInventory, GetInvItems);
    jint itemsCount = KryptopzJava::Call<jint>(ItemsList, Methods.find("sizeMethodId")->second);
    std::cout << std::format("{} Items\n", itemsCount);
    
    jmethodID ItemID = Methods.find("ItemID")->second;

    for (jint i = 0; i < itemsCount; ++i)
    {
        jobject itemObject = KryptopzJava::Call<jobject>(ItemsList, Methods.find("getMethodId")->second);
        jstring sItem = pJNI->Call(itemObject, ItemID);//static_cast<jstring>(KryptopzJava::Call<jstring>(itemObject, ItemID));
        const char* ItemNameCStr = ToString(sItem);
        std::cout << std::format("ItemFound -> {}\n", ItemNameCStr);
    }
}*/
void KryptopzSDK::Bindings::Player::GiveItem(const char* ItemID, const int Amount)
{
    const jstring itemNameJString = pJNI->NewStringUTF(ItemID);
    //pJNI->CallBooleanMethod(JavaGlobals::instances.g_inventoryInstance, JavaGlobals::methods.addItemMethodId, itemNameJString, Amount);
    pJNI->DeleteLocalRef(itemNameJString);
}
vector<int> KryptopzSDK::Bindings::Player::GetCoords(jobject Player) {
    vector<int> Location;
    
    jclass LocationClass = pJNI->FindClass("zombie/characters/IsoGameCharacter$Location");
    jmethodID PlayerGetX = pJNI->GetMethodID(LocationClass, "getX", "()I");
    jmethodID PlayerGetY = pJNI->GetMethodID(LocationClass, "getY", "()I");
    jmethodID PlayerGetZ = pJNI->GetMethodID(LocationClass, "getZ", "()I");

    Location.push_back(pJNI->CallIntMethod(Player, PlayerGetX));
    Location.push_back(pJNI->CallIntMethod(Player, PlayerGetY));
    Location.push_back(pJNI->CallIntMethod(Player, PlayerGetZ));

    std::cout << std::format("X -> {}  |  Y -> {}  |  Z -> {}\n", Location[0], Location[1], Location[2]);

    return Location;
}

/*class Item
{
public:
    jobject oItem;
    Item(jobject oItem) : oItem(oItem){}
    const char* toString() const
    {
        jstring sItem = static_cast<jstring>(pJNI->CallObjectMethod(this->oItem, JavaGlobals::methods.itemToStringMethodId));
        return pJNI->GetStringUTFChars(sItem, nullptr);
    }
    const char* getId() const
    {
        if (JavaGlobals::classes.itemClass != nullptr)
        {
            jmethodID getIdMethod = pJNI->GetMethodID(JavaGlobals::classes.itemClass, "getFullName", "()Ljava/lang/String;");
            jstring sId = static_cast<jstring>(pJNI->CallObjectMethod(this->oItem, getIdMethod));
            return pJNI->GetStringUTFChars(sId, nullptr);
        } return "";
    }
};*/

    // Project Zomboid -> zombie/gameStates/MainScreenState.java
    void KryptopzSDK::Bindings::Game::UpdateGameState() {
        JavaCheck();
        const jobject MainScreenInstance = pJNI->GetStaticObjectField(FindClass("MainScreenState"), FindField("MainScreen"));
        const jobject InGameInstance = pJNI->GetStaticObjectField(FindClass("IngameState"), FindField("Ingame"));
    
        Instances["MainScreen"] = MainScreenInstance;
        Instances["IngameScreen"] = InGameInstance;
        Instances["GameStates"] = pJNI->GetStaticObjectField(FindClass("GameWindow"), FindField("GameStateMachine"));
        
        const jobject oGameStateStates = pJNI->GetStaticObjectField(FindClass("GameWindow"), FindField("GameStateMachine"));
        const jclass GameStateMachine = pJNI->FindClass("zombie/gameStates/GameStateMachine");
        const jobject CurrentState = pJNI->GetObjectField(oGameStateStates, pJNI->GetFieldID(GameStateMachine, "current", "Lzombie/gameStates/GameState;"));
    
        GAME_STATE = GAME_STATES::UNDEFINED;
        if (pJNI->IsSameObject(CurrentState, MainScreenInstance))
            GAME_STATE = GAME_STATES::MAIN_SCREEN;
        else if (pJNI->IsSameObject(CurrentState, InGameInstance))
            GAME_STATE = GAME_STATES::IN_GAME;
    }
    
    // Project Zomboid -> zombie/core/Core.java -> GameMode
    /*const char* GetGameMode()
    {
        if (JavaGlobals::classes.gameCoreClass != nullptr)
        {
            jfieldID GameModeID = pJNI->GetStaticFieldID(JavaGlobals::classes.gameCoreClass, "GameMode", "Ljava/lang/String;");
            return pJNI->GetStringUTFChars(static_cast<jstring>(pJNI->GetStaticObjectField(JavaGlobals::classes.gameCoreClass, GameModeID)), nullptr);
        } return "";
    }
    // Project Zomboid -> zombie/core/Core.java -> difficulty
    const char* GetDifficulty()
    {
        if (JavaGlobals::classes.gameCoreClass != nullptr)
        {
            jfieldID GameDifficultyID = pJNI->GetStaticFieldID(JavaGlobals::classes.gameCoreClass, "difficulty", "Ljava/lang/String;");
            return pJNI->GetStringUTFChars(static_cast<jstring>(pJNI->GetStaticObjectField(JavaGlobals::classes.gameCoreClass, GameDifficultyID)), nullptr);
        } return "";
    }*/
    // Project Zomboid -> zombie/core/Core.java -> bDebug
    void KryptopzSDK::Bindings::Game::SetDebug(bool bDebug) {
        pJNI->SetStaticBooleanField(FindClass("Core"), FindField("bDebug"), bDebug);
    }
    // Project Zomboid -> zombie/scripting/ScriptManager.java -> getAllItems()
    /*void GetAllItems()
    {
        jobject ItemsList = pJNI->CallObjectMethod(JavaGlobals::instances.g_scriptManagerInstance, JavaGlobals::methods.getItemsMethodId);
        jint itemsCount = pJNI->CallIntMethod(ItemsList, JavaGlobals::methods.sizeMethodId);
        std::cout << std::format("{} Items Found\n", itemsCount);

        for (jint i = 0; i < itemsCount; ++i)
        {
            Item oItem = Item(pJNI->CallObjectMethod(ItemsList, JavaGlobals::methods.getMethodId, i));

            std::cout << std::format("ItemFound -> {}\n", oItem.toString());
            std::cout << std::format("         |_> {}\n", oItem.getId());
        }
    }*/

/*class Server
{
public:
    vector<jobject> GetPlayers()
    {
        vector<jobject> Players = {};
        
        jobject gameClientInstance = JavaGlobals::instances.g_gameClientInstance;
        jmethodID getPlayersMethodId = JavaGlobals::g_jniEnv->GetMethodID(JavaGlobals::classes.gameClientClass, "getPlayers", "()Ljava/util/ArrayList;");
        jobject playersList = JavaGlobals::g_jniEnv->CallObjectMethod(gameClientInstance, getPlayersMethodId);

        jint playersCount = JavaGlobals::g_jniEnv->CallIntMethod(playersList, JavaGlobals::methods.sizeMethodId);
        jmethodID getUsernameMethodId = JavaGlobals::g_jniEnv->GetMethodID(JavaGlobals::classes.isoPlayerClass, "getUsername", "()Ljava/lang/String;");
        std::cout << std::format("{} players found\n", playersCount);

        for (jint i = 0; i < playersCount; ++i) {
            jobject playerObject = JavaGlobals::g_jniEnv->CallObjectMethod(playersList, JavaGlobals::methods.getMethodId, i);
            jstring usernameJString = static_cast<jstring>(JavaGlobals::g_jniEnv->CallObjectMethod(playerObject, getUsernameMethodId));
            const char* usernameCStr = JavaGlobals::g_jniEnv->GetStringUTFChars(usernameJString, nullptr);

            std::cout << usernameCStr;

            Player::GetCoords(playerObject);
            
            //Player (playerObject);
            Players.push_back(playerObject);
            
            JavaGlobals::g_jniEnv->ReleaseStringUTFChars(usernameJString, usernameCStr);
            JavaGlobals::g_jniEnv->DeleteLocalRef(usernameJString);
            JavaGlobals::g_jniEnv->DeleteLocalRef(playerObject);
        }

        return Players;
    }
};*/
