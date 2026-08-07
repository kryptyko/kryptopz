#pragma once
#pragma warning(disable: 4793)
#include "globals.hpp"

#include <Windows.h>
#include <vector>
#include <jni.h>
#include "kryptopz_java.hpp"
#include "../gui/gui.hpp"
#include "../console/color.hpp"

namespace KryptopzSDK
{
    using namespace std;
    using namespace KryptopzJava;

    namespace Bindings
    {
        bool JavaCheck();
        namespace Player
        {            
            bool AttachJVM();
            
            void CallMethod(const char* MethodName, bool Value = false);
            void CallMethod(const char* MethodName, const char* Value);
            void SetUnlimitedCarry(bool Value = true);
            void SetCheatDirect(const char* cheatTypeName, bool enable = true);
            void Test();
            void JavaDebug();

            //void GetInventoryItems();
            void GiveItem(const char* ItemID, const int Amount = 1);
            vector<int> GetCoords(jobject Player);
        }

        namespace Game {
            void UpdateGameState();
            void SetDebug(bool bDebug = true);
        }
    }
}
