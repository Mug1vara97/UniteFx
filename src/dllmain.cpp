#include "Common.h"
#include "ClassFactory.h"
#include "Logger.h"
#include <shlobj.h>

namespace
{
    // Runs even if later COM init fails — proves audiodg LoadLibrary'd us.
    void BreadcrumbLoad()
    {
        wchar_t dir[MAX_PATH]{};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_COMMON_APPDATA, nullptr, 0, dir)))
            return;
        std::wstring path = dir;
        path += L"\\Leppsoft\\UniteFx";
        SHCreateDirectoryExW(nullptr, path.c_str(), nullptr);
        path += L"\\loadtrace.txt";

        wchar_t mod[MAX_PATH]{};
        GetModuleFileNameW(g_hModule, mod, MAX_PATH);

        HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return;

        SYSTEMTIME st{};
        GetLocalTime(&st);
        wchar_t line[768]{};
        wsprintfW(line, L"%04u-%02u-%02u %02u:%02u:%02u.%03u PID=%u ATTACH %s\r\n",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
            GetCurrentProcessId(), mod);
        DWORD written = 0;
        WriteFile(f, line, (DWORD)(wcslen(line) * sizeof(wchar_t)), &written, nullptr);
        CloseHandle(f);
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    switch (reason)
    {
    case DLL_PROCESS_ATTACH:
        g_hModule = hModule;
        DisableThreadLibraryCalls(hModule);
        BreadcrumbLoad();
        break;
    case DLL_PROCESS_DETACH:
        break;
    }
    return TRUE;
}

STDAPI DllCanUnloadNow()
{
    return (g_cDllRef == 0) ? S_OK : S_FALSE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv)
{
    if (!ppv) return E_POINTER;
    *ppv = nullptr;

    if (!IsEqualCLSID(rclsid, CLSID_UniteFx) &&
        !IsEqualCLSID(rclsid, CLSID_UniteFxAggregate) &&
        !IsEqualCLSID(rclsid, CLSID_UniteFxAlt))
    {
        return CLASS_E_CLASSNOTAVAILABLE;
    }

    auto* factory = new (std::nothrow) ClassFactory(rclsid);
    if (!factory) return E_OUTOFMEMORY;

    HRESULT hr = factory->QueryInterface(riid, ppv);
    factory->Release();
    return hr;
}

STDAPI DllRegisterServer()
{
    return RegisterApoServer();
}

STDAPI DllUnregisterServer()
{
    return UnregisterApoServer();
}
