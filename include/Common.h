#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <strsafe.h>

#include <audioenginebaseapo.h>
#include <mmdeviceapi.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include <mutex>
#include <thread>
#include <cmath>
#include <cstring>
#include <new>

#include "Guids.h"

inline LONG g_cDllRef = 0;
inline HINSTANCE g_hModule = nullptr;

inline void DllAddRef()  { InterlockedIncrement(&g_cDllRef); }
inline void DllRelease() { InterlockedDecrement(&g_cDllRef); }

inline std::wstring GuidToString(const GUID& g)
{
    wchar_t buf[64]{};
    StringCchPrintfW(buf, 64,
        L"{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
        g.Data1, g.Data2, g.Data3,
        g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
        g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return buf;
}

inline bool StringToGuid(const wchar_t* s, GUID& out)
{
    return CLSIDFromString(s, &out) == S_OK;
}

inline float DbToLinear(float db)
{
    return powf(10.0f, db / 20.0f);
}
