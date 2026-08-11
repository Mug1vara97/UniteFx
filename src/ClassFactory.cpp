#include "ClassFactory.h"
#include "UniteFx.h"
#include "UniteFxAggregate.h"
#include "Logger.h"

ClassFactory::ClassFactory(REFCLSID clsid) : m_clsid(clsid)
{
    DllAddRef();
}

STDMETHODIMP ClassFactory::QueryInterface(REFIID riid, void** ppv)
{
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_IClassFactory)
        *ppv = static_cast<IClassFactory*>(this);
    else
        return E_NOINTERFACE;
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) ClassFactory::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

STDMETHODIMP_(ULONG) ClassFactory::Release()
{
    LONG c = InterlockedDecrement(&m_cRef);
    if (c == 0)
    {
        DllRelease();
        delete this;
    }
    return c;
}

STDMETHODIMP ClassFactory::CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv)
{
    if (IsEqualCLSID(m_clsid, CLSID_UniteFx) || IsEqualCLSID(m_clsid, CLSID_UniteFxAlt))
        return UniteFx::CreateInstance(pUnkOuter, riid, ppv);
    if (IsEqualCLSID(m_clsid, CLSID_UniteFxAggregate))
        return UniteFxAggregate::CreateInstance(pUnkOuter, riid, ppv);
    return CLASS_E_CLASSNOTAVAILABLE;
}

STDMETHODIMP ClassFactory::LockServer(BOOL fLock)
{
    if (fLock) DllAddRef();
    else DllRelease();
    return S_OK;
}

namespace
{
    HRESULT RegisterClsid(REFCLSID clsid, const wchar_t* friendlyName)
    {
        wchar_t modulePath[MAX_PATH]{};
        if (!GetModuleFileNameW(g_hModule, modulePath, MAX_PATH))
            return HRESULT_FROM_WIN32(GetLastError());

        const std::wstring clsidStr = GuidToString(clsid);
        std::wstring keyPath = L"CLSID\\" + clsidStr;
        std::wstring inproc = keyPath + L"\\InprocServer32";
        std::wstring apoPath = std::wstring(L"AudioEngine\\AudioProcessingObjects\\") + clsidStr;

        HKEY key = nullptr;
        LONG err = RegCreateKeyExW(HKEY_CLASSES_ROOT, keyPath.c_str(), 0, nullptr, 0,
            KEY_WRITE, nullptr, &key, nullptr);
        if (err != ERROR_SUCCESS) return HRESULT_FROM_WIN32(err);
        RegSetValueExW(key, nullptr, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(friendlyName),
            (DWORD)((wcslen(friendlyName) + 1) * sizeof(wchar_t)));
        RegCloseKey(key);

        err = RegCreateKeyExW(HKEY_CLASSES_ROOT, inproc.c_str(), 0, nullptr, 0,
            KEY_WRITE, nullptr, &key, nullptr);
        if (err != ERROR_SUCCESS) return HRESULT_FROM_WIN32(err);
        RegSetValueExW(key, nullptr, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(modulePath),
            (DWORD)((wcslen(modulePath) + 1) * sizeof(wchar_t)));
        const wchar_t* threading = L"Both";
        RegSetValueExW(key, L"ThreadingModel", 0, REG_SZ,
            reinterpret_cast<const BYTE*>(threading),
            (DWORD)((wcslen(threading) + 1) * sizeof(wchar_t)));
        RegCloseKey(key);

        // APO registration under HKCR\AudioEngine\... (Ghidra uses HKEY_CLASSES_ROOT)
        // Resolves to HKLM\SOFTWARE\Classes\AudioEngine\AudioProcessingObjects
        err = RegCreateKeyExW(HKEY_CLASSES_ROOT, apoPath.c_str(), 0, nullptr, 0,
            KEY_WRITE, nullptr, &key, nullptr);
        if (err == ERROR_SUCCESS)
        {
            RegSetValueExW(key, L"FriendlyName", 0, REG_SZ,
                reinterpret_cast<const BYTE*>(friendlyName),
                (DWORD)((wcslen(friendlyName) + 1) * sizeof(wchar_t)));
            const wchar_t* copyright = L"Copyright (C) 2016-2025 Leppsoft";
            RegSetValueExW(key, L"Copyright", 0, REG_SZ,
                reinterpret_cast<const BYTE*>(copyright),
                (DWORD)((wcslen(copyright) + 1) * sizeof(wchar_t)));
            DWORD major = UNITEFX_VERSION_MAJOR, minor = UNITEFX_VERSION_MINOR;
            // Match original Soundpad Lib.dll registration (0xE)
            DWORD flags =
                APO_FLAG_SAMPLESPERFRAME_MUST_MATCH |
                APO_FLAG_FRAMESPERSECOND_MUST_MATCH |
                APO_FLAG_BITSPERSAMPLE_MUST_MATCH |
                APO_FLAG_INPLACE;
            // 0x1|0x2|0x4|0x8 = 0xF; Soundpad used 0xE (no FRAMESPERSECOND). Prefer 0xE.
            flags = APO_FLAG_BITSPERSAMPLE_MUST_MATCH | APO_FLAG_INPLACE | APO_FLAG_SAMPLESPERFRAME_MUST_MATCH;
            DWORD one = 1;
            RegSetValueExW(key, L"MajorVersion", 0, REG_DWORD, reinterpret_cast<BYTE*>(&major), sizeof(major));
            RegSetValueExW(key, L"MinorVersion", 0, REG_DWORD, reinterpret_cast<BYTE*>(&minor), sizeof(minor));
            RegSetValueExW(key, L"Flags", 0, REG_DWORD, reinterpret_cast<BYTE*>(&flags), sizeof(flags));
            RegSetValueExW(key, L"MinInputConnections", 0, REG_DWORD, reinterpret_cast<BYTE*>(&one), sizeof(one));
            RegSetValueExW(key, L"MaxInputConnections", 0, REG_DWORD, reinterpret_cast<BYTE*>(&one), sizeof(one));
            RegSetValueExW(key, L"MinOutputConnections", 0, REG_DWORD, reinterpret_cast<BYTE*>(&one), sizeof(one));
            RegSetValueExW(key, L"MaxOutputConnections", 0, REG_DWORD, reinterpret_cast<BYTE*>(&one), sizeof(one));
            DWORD maxInst = 0xFFFFFFFF;
            RegSetValueExW(key, L"MaxInstances", 0, REG_DWORD, reinterpret_cast<BYTE*>(&maxInst), sizeof(maxInst));
            DWORD numIf = 1;
            RegSetValueExW(key, L"NumAPOInterfaces", 0, REG_DWORD, reinterpret_cast<BYTE*>(&numIf), sizeof(numIf));
            const std::wstring iid = GuidToString(__uuidof(IAudioProcessingObject));
            RegSetValueExW(key, L"APOInterface0", 0, REG_SZ,
                reinterpret_cast<const BYTE*>(iid.c_str()),
                (DWORD)((iid.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(key);
        }
        else
        {
            return HRESULT_FROM_WIN32(err);
        }

        return S_OK;
    }

    HRESULT UnregisterClsid(REFCLSID clsid)
    {
        const std::wstring clsidStr = GuidToString(clsid);
        std::wstring inproc = L"CLSID\\" + clsidStr + L"\\InprocServer32";
        std::wstring keyPath = L"CLSID\\" + clsidStr;
        std::wstring apoPath = std::wstring(L"AudioEngine\\AudioProcessingObjects\\") + clsidStr;

        RegDeleteKeyW(HKEY_CLASSES_ROOT, inproc.c_str());
        RegDeleteKeyW(HKEY_CLASSES_ROOT, keyPath.c_str());
        RegDeleteKeyW(HKEY_CLASSES_ROOT, apoPath.c_str());
        // Clean mistaken HKLM\AudioEngine path from older builds
        RegDeleteKeyW(HKEY_LOCAL_MACHINE, apoPath.c_str());
        return S_OK;
    }
}

HRESULT RegisterApoServer()
{
    HRESULT hr = RegisterClsid(CLSID_UniteFx, L"UniteFx");
    if (FAILED(hr)) return hr;
    hr = RegisterClsid(CLSID_UniteFxAggregate, L"UniteFxAggregate");
    if (FAILED(hr)) return hr;
    hr = RegisterClsid(CLSID_UniteFxAlt, L"UniteFx");
    return hr;
}

HRESULT UnregisterApoServer()
{
    UnregisterClsid(CLSID_UniteFx);
    UnregisterClsid(CLSID_UniteFxAggregate);
    UnregisterClsid(CLSID_UniteFxAlt);
    return S_OK;
}
