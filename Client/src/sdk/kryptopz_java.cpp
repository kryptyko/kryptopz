#include "kryptopz_java.hpp"

#pragma warning(disable: 4793)
#include "../console/color.hpp"

#include <Windows.h>
#include <jni.h>
#include <format>
#include <iostream>
#include <map>
#include <string>

JNIEnv* pJNI;
JavaVM* pJVM;

bool KryptopzJava::HookJVM()
{
    const HMODULE jvmHandle = GetModuleHandleW(L"jvm.dll");
    if (jvmHandle == nullptr) {
        std::cout << dye::light_red("[-]") << " Failed to get jvm.dll handle\n";
        return false;
    }
    
    const jniGetCreatedJavaVMs_t jniGetCreatedJavaVMs = reinterpret_cast<jniGetCreatedJavaVMs_t>(GetProcAddress(jvmHandle, "JNI_GetCreatedJavaVMs"));
    if (jniGetCreatedJavaVMs == nullptr) {
        std::cout << dye::light_red("[-]") << " Failed to get created JVMs\n";
        return false;
    }
    
    jniGetCreatedJavaVMs(&pJVM, 1, nullptr);
    return true;
}
void KryptopzJava::Unhook()
{
    if (pJVM != nullptr) {
        pJVM->DetachCurrentThread();
        pJVM = nullptr;
        pJNI = nullptr;
    }
}
bool KryptopzJava::Clean()
{
    if (pJNI != nullptr) {
        Classes.clear();
        Methods.clear();
        Fields.clear();
        return true;
    }
    return false;
}
bool KryptopzJava::InitClass(const string& Path, const string& Name)
{
    if (pJVM == nullptr || pJNI == nullptr)
        return false;
    jclass localClass = pJNI->FindClass(Path.c_str());
    if (localClass == nullptr) {
        if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
        return false;
    }
    jclass globalClass = (jclass)pJNI->NewGlobalRef(localClass);
    pJNI->DeleteLocalRef(localClass);
    Classes[Name] = globalClass;
    std::cout << dye::green("[+] ") << "Found class " << dye::on_yellow(" "+Name+" ") << " -> " << dye::light_purple(Path.c_str()) << "\n";
    return true;
}

jclass KryptopzJava::FindClass(const std::string& key) {
    jclass result = nullptr;
    _Tree<_Tmap_traits<string, _jclass*, less<string>, allocator<pair<const string, _jclass*>>, false>>::iterator it = Classes.find(key);
    if (it != Classes.end()) {
        result = it->second;
    }
    return result;
}

jmethodID KryptopzJava::FindMethod(const std::string& key) {
    jmethodID result = nullptr;
    _Tree<_Tmap_traits<string, _jmethodID*, less<string>, allocator<pair<const string, _jmethodID*>>, false>>::iterator it = Methods.find(key);
    if (it != Methods.end())
        result = it->second;
    return result;
}

jfieldID KryptopzJava::FindField(const std::string& key) {
    jfieldID result = nullptr;
    _Tree<_Tmap_traits<string, _jfieldID*, less<string>, allocator<pair<const string, _jfieldID*>>, false>>::iterator it = Fields.find(key);
    if (it != Fields.end())
        result = it->second;
    return result;
}
jobject KryptopzJava::FindInstance(const std::string& key) {
    jobject result = nullptr;
    _Tree<_Tmap_traits<string, _jobject*, less<string>, allocator<pair<const string, _jobject*>>, false>>::iterator it = Instances.find(key);
    if (it != Instances.end())
        result = it->second;
    return result;
}
bool KryptopzJava::InitMethod(jclass Class, const string& MethodName, const string& MethodSig, bool isStatic, const string& Alias)
{
    if (pJVM == nullptr || pJNI == nullptr)
        return false;
    
    jmethodID MethodID;
    if (isStatic)
        MethodID = pJNI->GetStaticMethodID(Class, MethodName.c_str(), MethodSig.c_str());
    else
        MethodID = pJNI->GetMethodID(Class, MethodName.c_str(), MethodSig.c_str());

    if (MethodID == nullptr)
        return false;

    if (Alias == "") {
        Methods[MethodName] = MethodID;
        std::cout << dye::green("[+] ") << "Created instance " << dye::on_yellow(" "+MethodName+" ") << "\n";
    } else {
        Methods[Alias] = MethodID;
        std::cout << dye::green("[+] ") << "Created instance " << dye::on_yellow(" "+Alias+" ") << "\n";
    }
    return true;
}
bool KryptopzJava::InitFieldID(jclass Class, const string& FieldName, const string& Type, bool isStatic, const string& Alias) {
    if (pJVM == nullptr || pJNI == nullptr)
        return false;
    jfieldID FieldID;
    if (isStatic)
        FieldID = pJNI->GetStaticFieldID(Class, FieldName.c_str(), Type.c_str());
    else
        FieldID = pJNI->GetFieldID(Class, FieldName.c_str(), Type.c_str());
    if(FieldID == nullptr)
        return false;

    if(Alias == "") {
        Fields[FieldName] = FieldID;
        std::cout << dye::green("[+]") << " Created FieldID " << dye::on_yellow(" "+FieldName+" ") << "\n";
    }
    else {
        Fields[Alias] = FieldID;
        std::cout << dye::green("[+]") << " Created FieldID " << dye::on_yellow(" "+Alias+" ") << "\n";
    }

    return true;
}

void KryptopzJava::InitInstances() {
    if (pJNI == nullptr) return;
    jclass PlayerClass = FindClass("IsoPlayer");
    if (PlayerClass != nullptr) {
        jmethodID getInstanceMethod = pJNI->GetStaticMethodID(PlayerClass, "getInstance", "()Lzombie/characters/IsoPlayer;");
        if (getInstanceMethod != nullptr) {
            jobject localPlayerLocal = pJNI->CallStaticObjectMethod(PlayerClass, getInstanceMethod);
            if (pJNI->ExceptionCheck()) pJNI->ExceptionClear();
            if (localPlayerLocal != nullptr) {
                Instances["LocalPlayer"] = pJNI->NewGlobalRef(localPlayerLocal);
                pJNI->DeleteLocalRef(localPlayerLocal);
                std::cout << dye::green("[+]") << " <Instance> LocalPlayer found\n";
            }
        }
    }
}

bool KryptopzJava::Initialize()
{
    Clean();
    
    std::cout << std::format("--------------------------------------\n");
    std::cout << dye::light_red_on_white(" KryptopzSDK ") << " Version " << dye::light_blue(SDK_VERSION) << "\n";
    std::cout << "Game Version " << dye::light_blue(GAME_VERSION) << "\n";
    // Hook JVM
    if (!HookJVM())
        return false;

    // Attach JNI
    if (pJVM != nullptr) {
        if(pJVM->AttachCurrentThread(reinterpret_cast<void**>(&pJNI), nullptr) != JNI_OK) {
            std::cout << dye::light_red("[-]") << " Kryptopz Hook " << dye::light_red("FAILED") <<"\n";
            return false;
        }
    }

    std::cout << dye::green("[+]") << " Kryptopz Hook " << dye::green("OK") << "\n"; 
    std::cout << std::format("--------------------------------------\n");

    // Java Utils
    if(!InitClass("java/util/ArrayList", "ArrayList")) return false;
    jclass ArrayListClass = Classes.find("ArrayList")->second;
    if(!InitMethod(ArrayListClass, "toString", "()Ljava/lang/String;", false, "toStringMethod")) return false;
    if(!InitMethod(ArrayListClass, "size", "()I", false, "sizeMethodId")) return false;
    if(!InitMethod(ArrayListClass, "get", "(I)Ljava/lang/Object;", false, "getMethodId")) return false;
    
    // Player
    if(!InitClass("zombie/characters/IsoPlayer", "IsoPlayer")) return false;
    if(!InitClass("zombie/inventory/InventoryItem", "InventoryItem")) return false;
    if(!InitClass("zombie/inventory/ItemContainer", "ItemContainer")) return false;

    // Game States
    if(!InitClass("zombie/gameStates/MainScreenState", "MainScreenState")) return false;
    if(!InitClass("zombie/gameStates/IngameState", "IngameState")) return false;
    if(!InitClass("zombie/gameStates/GameStateMachine", "GameStateMachine")) return false;

    // Root
    if(!InitClass("zombie/GameWindow", "GameWindow")) return false;
    if(!InitClass("zombie/core/Core", "Core")) return false;

    // Scripting
    if(!InitClass("zombie/scripting/ScriptManager", "ScriptManager")) return false;
    if(!InitClass("zombie/scripting/objects/Item", "ScriptingItem")) return false;
    
    // Init Classes Methods
    if(!InitMethod(FindClass("ItemContainer"), "getItems", "()Ljava/util/ArrayList;")) return false;
    if(!InitMethod(FindClass("ItemContainer"), "setCapacity", "(I)V")) return false;

    if(!InitMethod(FindClass("InventoryItem"), "getFullType", "()Ljava/lang/String;", false, "ItemID")) return false;
    if(!InitMethod(FindClass("InventoryItem"), "getName", "()Ljava/lang/String;")) return false;
    if(!InitMethod(FindClass("InventoryItem"), "getDisplayCategory", "()Ljava/lang/String;")) return false;
    
    if(!InitMethod(FindClass("IsoPlayer"), "isNearVehicle", "()Ljava/lang/Boolean;", false, "ItemID")) return false;
    if(!InitMethod(FindClass("IsoPlayer"), "getPrimaryHandItem", "()Lzombie/inventory/InventoryItem;")) return false;
    if(!InitMethod(FindClass("IsoPlayer"), "setMaxWeight", "(I)V")) return false;
    if(!InitMethod(FindClass("IsoPlayer"), "getInventory", "()Lzombie/inventory/ItemContainer;")) return false;

    jclass handWeaponClass = FindClass("zombie/inventory/types/HandWeapon");
    if (handWeaponClass != nullptr) {
        InitMethod(handWeaponClass, "isRanged", "()Z");
        pJNI->DeleteLocalRef(handWeaponClass);
    }
    
    if(!InitMethod(FindClass("Core"), "getInstance", "()Lzombie/core/Core;", true, "GetCoreInstance")) return false;
    if(!InitMethod(FindClass("Core"), "getZoom", "(I)F", false, "getZoom")) return false;
    if(!InitMethod(FindClass("IsoPlayer"), "getInventory", "()Lzombie/inventory/ItemContainer;")) return false;

    // Init Fields
    if(!InitFieldID(FindClass("IsoPlayer"), "inventory", "Lzombie/inventory/ItemContainer;", false, "LocalPlayerInventory")) return false;
    if(!InitFieldID(FindClass("GameWindow"), "states", "Lzombie/gameStates/GameStateMachine;", true, "GameStateMachine")) return false;
    if(!InitFieldID(FindClass("MainScreenState"), "instance", "Lzombie/gameStates/MainScreenState;", true, "MainScreen")) return false;
    if(!InitFieldID(FindClass("IngameState"), "instance", "Lzombie/gameStates/IngameState;", true, "Ingame")) return false;
    if(!InitFieldID(FindClass("GameStateMachine"), "current", "Lzombie/gameStates/GameState;", false, "CurrentState")) return false;
    if(!InitFieldID(FindClass("Core"), "bDebug", "Z", true, "bDebug")) return false;


    if(!InitFieldID(FindClass("IngameState"), "showAnimationViewer", "Z")) return false; //showAnimationViewer
    if(!InitFieldID(FindClass("IngameState"), "showAttachmentEditor", "Z")) return false; //showAttachmentEditor
    if(!InitFieldID(FindClass("IngameState"), "showChunkDebugger", "Z")) return false; //showChunkDebugger
    if(!InitFieldID(FindClass("IngameState"), "showGlobalObjectDebugger", "Z")) return false; //showGlobalObjectDebugger
    // if(!InitFieldID(FindClass("IngameState"), "showVehicleEditor", "")) return false; //showVehicleEditor
    // if(!InitFieldID(FindClass("IngameState"), "showWorldMapEditor", "")) return false; //showWorldMapEditor

    // Init Game Instances
    InitInstances();

    std::cout << dye::light_blue("[?]") << std::format(" Classes Map Size {}\n", Classes.size());
    std::cout << dye::light_blue("[?]") << std::format(" Instances Map Size {}\n", Instances.size());
    std::cout << dye::light_blue("[?]") << std::format(" Methods Map Size {}\n", Methods.size());
    std::cout << dye::light_blue("[?]") << std::format(" Fields Map Size {}\n", Fields.size());
    
    return true;
}

void KryptopzJava::Destroy()
{
    if (Clean())
        Unhook();
}
void KryptopzJava::Reload()
{
    if (Clean())
        Unhook();
    Initialize();
}
