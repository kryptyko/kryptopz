#pragma once
#pragma warning(disable: 4793)
#include "../console/color.hpp"

#include "globals.hpp"
#include <Windows.h>
#include <jni.h>
#include <format>
#include <iostream>
#include <map>
#include <string>

using jniGetCreatedJavaVMs_t = jint(*)(JavaVM** vmBuf, jsize bufLen, jsize* nVMs);

namespace KryptopzJava
{
    using namespace std;
    
    bool HookJVM();
    void Unhook();
    bool Clean();
    bool Initialize();
    void Destroy();
    void Reload();
    
    bool InitClass(const string& Path, const string& Name);
    bool InitMethod(jclass Class, const string& MethodName, const string& MethodSig, bool isStatic = false, const string& Alias = "");
    bool InitFieldID(jclass Class, const string& FieldName, const string& Type, bool isStatic = false, const string& Alias = "");
    void InitInstances();

    jclass FindClass(const std::string& key);
    jfieldID FindField(const std::string& key);
    jobject FindInstance(const std::string& key);
    jmethodID FindMethod(const std::string& key);
};
