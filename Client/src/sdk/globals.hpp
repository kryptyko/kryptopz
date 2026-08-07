#pragma once

#include <jni.h>
#include <map>
#include <string>

extern JavaVM* pJVM;
extern JNIEnv* pJNI;
inline const char* GAME_VERSION = "v41.78.16";
inline const char* SDK_VERSION = "v0.1.8";
inline std::map<std::string, jclass> Classes;
inline std::map<std::string, jobject> Instances;
inline std::map<std::string, jfieldID> Fields;
inline std::map<std::string, jmethodID> Methods;

enum GAME_TYPE {
    MULTIPLAYER,
    SINGLEPLAYER
};
enum GAME_STATES {
    UNDEFINED,
    CHOOSE_GAME_INFO,
    LOADING,
    IN_GAME,
    MAIN_SCREEN,
    TOS_LOGO,
    LOADING_QUEUE
};

inline const char* GAME_MODE = NULL;
inline const char* GAME_DIFFICULTY = NULL;
inline bool GLOBAL_SCROLLING = false;
inline bool GLOBAL_CLICKS = false;
inline GAME_STATES GAME_STATE = UNDEFINED;
inline bool BACKGROUND_THREAD_RUNNING = false;
