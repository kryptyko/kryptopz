#pragma once
#include <vector>
#include <jni.h>
#include "../../../includes.h"
#include "../../../jvm/jvm.h"

struct PlayerInfo {
    std::string username;
    std::string accessLevel;
    std::string showTag;
    std::string onlineID;
    std::string playerIndex;
    std::string serverPlayerIndex;
    std::string maxWeightDelta;
    std::string currentSpeed;
    std::string maxSpeed;
    std::string forname;
    std::string surname;
    jobject playerObject; // Store the player object
};

// GLOBALS
inline std::vector<PlayerInfo> onlinePlayersInfo;
inline std::vector<std::string> onlinePlayersCombo;// = { "Player 1", "Player 2", "Player 3", "Player 4" };
inline std::string selectedPlayer;
static int filterIndex = 0;

inline std::string GetStringField(jobject object, jfieldID fieldId) {
    jstring fieldValue = static_cast<jstring>(javaGlobals.g_jniEnv->GetObjectField(object, fieldId));
    const char* str = javaGlobals.g_jniEnv->GetStringUTFChars(fieldValue, nullptr);
    std::string result(str);
    javaGlobals.g_jniEnv->ReleaseStringUTFChars(fieldValue, str);
    return result;
}
inline void UpdatePlayers()
{
    if ((javaGlobals.g_javaVm == nullptr || javaGlobals.g_jniEnv == nullptr))
    {
        CleanupJavaVM();
        InitializeJavaVM();
    }
    
    onlinePlayersInfo.clear();
    onlinePlayersCombo.clear();

    jobject gameClientInstance = javaGlobals.instances.g_gameClientInstance;
    jmethodID getPlayersMethodId = javaGlobals.g_jniEnv->GetMethodID(javaGlobals.classes.gameClientClass, "getConnectedPlayers", "()Ljava/util/ArrayList;");
    jobject playersList = javaGlobals.g_jniEnv->CallObjectMethod(gameClientInstance, getPlayersMethodId);
    
    jint playersCount = javaGlobals.g_jniEnv->CallIntMethod(playersList, javaGlobals.methods.sizeMethodId);
    jmethodID getUsernameMethodId = javaGlobals.g_jniEnv->GetMethodID(javaGlobals.classes.isoPlayerClass, "getUsername", "()Ljava/lang/String;");
    Hook::logs.addLog("%i players found", playersCount);
    
    for (jint i = 0; i < playersCount; ++i) {
        jobject playerObject = javaGlobals.g_jniEnv->CallObjectMethod(playersList, javaGlobals.methods.getMethodId, i);
        jstring usernameJString = static_cast<jstring>(javaGlobals.g_jniEnv->CallObjectMethod(playerObject, getUsernameMethodId));
        const char* usernameCStr = javaGlobals.g_jniEnv->GetStringUTFChars(usernameJString, nullptr);
        onlinePlayersCombo.push_back(std::string(usernameCStr));

        PlayerInfo playerInfo = {
            std::string(usernameCStr),
            GetStringField(playerObject, javaGlobals.fields.accessLevelFieldId),
            javaGlobals.g_jniEnv->GetBooleanField(playerObject, javaGlobals.fields.showTagFieldId) ? "true" : "false",
            std::to_string(javaGlobals.g_jniEnv->GetShortField(playerObject, javaGlobals.fields.onlineIDFieldId)),
            std::to_string(javaGlobals.g_jniEnv->GetIntField(playerObject, javaGlobals.fields.playerIndexFieldId)),
            std::to_string(javaGlobals.g_jniEnv->GetIntField(playerObject, javaGlobals.fields.serverPlayerIndexFieldId)),
            std::to_string(javaGlobals.g_jniEnv->GetFloatField(playerObject, javaGlobals.fields.maxWeightDeltaFieldId)),
            std::to_string(javaGlobals.g_jniEnv->GetFloatField(playerObject, javaGlobals.fields.currentSpeedFieldId)),
            std::to_string(javaGlobals.g_jniEnv->GetFloatField(playerObject, javaGlobals.fields.maxSpeedFieldId)),
            GetStringField(playerObject, javaGlobals.fields.fornameFieldId),
            GetStringField(playerObject, javaGlobals.fields.surnameFieldId),
            playerObject // Store the player object
        };
        onlinePlayersInfo.push_back(playerInfo);
        selectedPlayer = usernameCStr;

        javaGlobals.g_jniEnv->ReleaseStringUTFChars(usernameJString, usernameCStr);
        javaGlobals.g_jniEnv->DeleteLocalRef(usernameJString);
        javaGlobals.g_jniEnv->DeleteLocalRef(playerObject);
    }
    javaGlobals.g_jniEnv->DeleteLocalRef(playersList);
}
inline PlayerInfo GetPlayerInfo(const std::string& username) {
    for (const auto& playerInfo : onlinePlayersInfo) {
        if (playerInfo.username == username)
            return playerInfo;
    }
    return {};
}
inline void KillPlayer(jobject oPlayer)
{
    if ((javaGlobals.g_javaVm == nullptr || javaGlobals.g_jniEnv == nullptr))
    {
        CleanupJavaVM();
        InitializeJavaVM();
    }
    
    jobject gameClientInstance = javaGlobals.instances.g_gameClientInstance;
    jmethodID sendPlayerDeathMethodId = javaGlobals.g_jniEnv->GetStaticMethodID(javaGlobals.classes.gameClientClass, "sendPlayerDeath", "(Lzombie/characters/IsoPlayer;)V");
    if (sendPlayerDeathMethodId != nullptr)
        javaGlobals.g_jniEnv->CallObjectMethod(gameClientInstance, sendPlayerDeathMethodId, oPlayer);
    else
        Hook::logs.addLog("[!] Failed to find sendPlayerDeath static method id");
}
inline void ReadServerMods()
{
    if ((javaGlobals.g_javaVm == nullptr || javaGlobals.g_jniEnv == nullptr))
    {
        CleanupJavaVM();
        InitializeJavaVM();
    }
    
    jobject gameClientInstance = javaGlobals.instances.g_gameClientInstance;
    jfieldID ModsFieldId = javaGlobals.g_jniEnv->GetFieldID(javaGlobals.classes.gameClientClass, "ServerMods", "Ljava/util/ArrayList;");
    if (ModsFieldId == nullptr) {
        Hook::logs.addLog("[!] Failed to get ServerMods field ID");
        return;
    }

    jobject serverModsObject = javaGlobals.g_jniEnv->GetObjectField(gameClientInstance, ModsFieldId);
    if (serverModsObject == nullptr) {
        Hook::logs.addLog("[!] Failed to get ServerMods object");
        return;
    }

    // Step 5: Manipulate the ArrayList
    jclass arrayListClass = javaGlobals.g_jniEnv->FindClass("java/util/ArrayList");
    if (arrayListClass == nullptr) {
        std::cerr << "Failed to get ArrayList class reference" << std::endl;
        return;
    }

    jmethodID sizeMethodID = javaGlobals.g_jniEnv->GetMethodID(arrayListClass, "size", "()I");
    jmethodID getMethodID = javaGlobals.g_jniEnv->GetMethodID(arrayListClass, "get", "(I)Ljava/lang/Object;");
    if (sizeMethodID == nullptr || getMethodID == nullptr) {
        std::cerr << "Failed to get ArrayList method IDs" << std::endl;
        return;
    }

    jint size = javaGlobals.g_jniEnv->CallIntMethod(serverModsObject, sizeMethodID);
    for (jint i = 0; i < size; ++i) {
        jobject element = javaGlobals.g_jniEnv->CallObjectMethod(serverModsObject, getMethodID, i);
        const char* str = javaGlobals.g_jniEnv->GetStringUTFChars(static_cast<jstring>(element), nullptr);
        Hook::logs.addLog("[+] Server Mod %i -> %s\n", i, str);
        javaGlobals.g_jniEnv->ReleaseStringUTFChars(static_cast<jstring>(element), str);
        javaGlobals.g_jniEnv->DeleteLocalRef(element);
    }

    // Clean up local references
    javaGlobals.g_jniEnv->DeleteLocalRef(serverModsObject);
    javaGlobals.g_jniEnv->DeleteLocalRef(arrayListClass);
}

inline std::vector<std::string> AntiCheatMods = { "AntiManquitos" };

// UpdatePlayers();

inline void RenderOnlinePlayers() {
    ImGui::SetCursorPos({ 25, 100 });
    ImGui::BeginChild("##OnlinePlayers", ImVec2(275, 225), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
        auto playerInfo = GetPlayerInfo(selectedPlayer);
        if (ImGui::Button("Load Server Mods"))
            ReadServerMods();
        ImGui::SameLine();
        if (ImGui::Button("Kill Player"))
            KillPlayer(playerInfo.playerObject);
        
        ImGui::Text("Player Info");
        if (!playerInfo.username.empty()) {
            ImGui::Text("username: %s", playerInfo.username.c_str());
            ImGui::Text("accessLevel: %s", playerInfo.accessLevel.c_str());
            ImGui::Text("showTag: %s", playerInfo.showTag.c_str());
            ImGui::Text("onlineID: %s", playerInfo.onlineID.c_str());
            ImGui::Text("playerIndex: %s", playerInfo.playerIndex.c_str());
            ImGui::Text("serverPlayerIndex: %s", playerInfo.serverPlayerIndex.c_str());
            ImGui::Text("maxWeightDelta: %s", playerInfo.maxWeightDelta.c_str());
            ImGui::Text("currentSpeed: %s", playerInfo.currentSpeed.c_str());
            ImGui::Text("maxSpeed: %s", playerInfo.maxSpeed.c_str());
            ImGui::Text("forname: %s", playerInfo.forname.c_str());
            ImGui::Text("surname: %s", playerInfo.surname.c_str());
            
        } else {
            ImGui::Text("No player selected");
        }
    ImGui::EndChild();

    ImGui::SetCursorPos({ 310, 100 });
    ImGui::BeginGroup(); {
        if (ImGui::Button("Update Players"))
            UpdatePlayers();
        ImGui::BeginChild("##SelectPlayers", ImVec2(180, 45), false, ImGuiWindowFlags_NoScrollbar);
            ImGui::SetNextItemWidth(60.0f);
            if (onlinePlayersCombo.size() > 0)
            {
                std::vector<const char*> onlinePlayersCStr;
                for (const auto& player : onlinePlayersCombo) {
                    onlinePlayersCStr.push_back(player.c_str());
                }
                if(ImGui::Combo("Players", &filterIndex, onlinePlayersCStr.data(), onlinePlayersCStr.size()))
                    selectedPlayer = onlinePlayersCombo.at(filterIndex);
            }
        ImGui::EndChild();
    }
    ImGui::EndGroup();
}