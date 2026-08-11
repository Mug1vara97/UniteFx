// EndpointAttach — install/uninstall UniteFx as capture Stream Effect (SFX) APO.
// Run elevated (Administrator).
//
// Usage:
//   EndpointAttach.exe list
//   EndpointAttach.exe install [default|index| {device-guid} ]
//   EndpointAttach.exe uninstall [default|index| {device-guid} ]
//
#include <windows.h>
#include <tlhelp32.h>
#include <aclapi.h>
#include <sddl.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <algorithm>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "advapi32.lib")

// Soundpad installs capture APO as 0AC3 (Lib.dll ClassFactory rejects 0AC1 → 0x80040111).
static const GUID CLSID_UniteFxSfx =
{ 0x27384E53, 0x9860, 0x0AC3, { 0x95, 0x19, 0xC6, 0x0E, 0xBC, 0xAA, 0x2C, 0x71 } };
static const GUID CLSID_UniteFxLegacy =
{ 0x27384E53, 0x9860, 0x0AC1, { 0x95, 0x19, 0xC6, 0x0E, 0xBC, 0xAA, 0x2C, 0x71 } };

static const wchar_t* kSfxKey          = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},5";
// CompositeFX: Stream=13, Mode=14, Endpoint=15 (SDK audioenginebaseapo.h)
static const wchar_t* kCompositeStreamKey = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},13";
static const wchar_t* kCompositeEndpointKey = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},15";
static const wchar_t* kSfxModesKey     = L"{d3993a3f-99c2-4402-b5ec-a92a0367664b},5";
static const wchar_t* kDefaultMode     = L"{C18E2F7E-933D-4965-B7D1-1EEF228D2AF3}";
static const wchar_t* kDisableSysFxKey = L"{1da5d803-d492-4edd-8c23-e0c0ffee7f0e},5";
// Realtek capture APO previously chained after Soundpad in CompositeFX
static const wchar_t* kRealtekApoClsid = L"{AB3B404A-B18F-4B4F-B91F-77F2DE95EB18}";
static const wchar_t* kApplyToCapture  = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},33";
static const wchar_t* kFxAssociation   = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},0";
static const wchar_t* kKsNodeAny       = L"{00000000-0000-0000-0000-000000000000}";
static const wchar_t* kMmCapture       = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Capture";
static const wchar_t* kLeppRoot        = L"SOFTWARE\\Leppsoft\\UniteFx";
static const wchar_t* kProtectedDgPath = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Audio";
static const wchar_t* kProtectedDgName = L"DisableProtectedAudioDG";

struct DeviceInfo
{
    std::wstring guid;   // {xxxxxxxx-...}
    std::wstring name;
    bool active = false;
};

static std::wstring GuidToString(const GUID& g)
{
    wchar_t buf[64]{};
    StringFromGUID2(g, buf, 64);
    return buf;
}

static std::wstring ToLower(std::wstring s)
{
    std::transform(s.begin(), s.end(), s.begin(), ::towlower);
    return s;
}

static bool IsOurSfxClsid(const std::wstring& s)
{
    const std::wstring a = ToLower(GuidToString(CLSID_UniteFxSfx));
    const std::wstring b = ToLower(GuidToString(CLSID_UniteFxLegacy));
    const std::wstring t = ToLower(s);
    return t == a || t == b;
}

static bool PreflightCoCreate()
{
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool needUninit = SUCCEEDED(hrCo);

    IUnknown* unk = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_UniteFxSfx, nullptr, CLSCTX_INPROC_SERVER,
        IID_IUnknown, reinterpret_cast<void**>(&unk));
    if (SUCCEEDED(hr) && unk)
    {
        unk->Release();
        wprintf(L"Preflight CoCreate(0AC3) OK\n");
        if (needUninit) CoUninitialize();
        return true;
    }
    wprintf(L"Preflight CoCreate(0AC3) FAILED: 0x%08lx\n", hr);
    wprintf(L"Aborting install so the mic is not broken. Fix COM registration first:\n");
    wprintf(L"  regsvr32 /s <path>\\UniteFx.dll   OR point InprocServer32 0AC3 to signed Lib.dll\n");
    if (needUninit) CoUninitialize();
    return false;
}

static LONG SetSz(HKEY key, const wchar_t* name, const wchar_t* value)
{
    return RegSetValueExW(key, name, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(value),
        (DWORD)((wcslen(value) + 1) * sizeof(wchar_t)));
}

static LONG SetDword(HKEY key, const wchar_t* name, DWORD value)
{
    return RegSetValueExW(key, name, 0, REG_DWORD,
        reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

static LONG SetMultiSz(HKEY key, const wchar_t* name, const wchar_t* value)
{
    // REG_MULTI_SZ: value\0\0
    size_t n = wcslen(value);
    std::vector<wchar_t> buf(n + 2, 0);
    wmemcpy(buf.data(), value, n);
    return RegSetValueExW(key, name, 0, REG_MULTI_SZ,
        reinterpret_cast<const BYTE*>(buf.data()),
        (DWORD)((n + 2) * sizeof(wchar_t)));
}

// REG_MULTI_SZ from multiple strings (e.g. APO chain)
static LONG SetMultiSzList(HKEY key, const wchar_t* name, const std::vector<std::wstring>& values)
{
    size_t chars = 1; // final NUL
    for (const auto& v : values)
        chars += v.size() + 1;
    std::vector<wchar_t> buf(chars, 0);
    size_t o = 0;
    for (const auto& v : values)
    {
        wmemcpy(buf.data() + o, v.c_str(), v.size());
        o += v.size() + 1;
    }
    return RegSetValueExW(key, name, 0, REG_MULTI_SZ,
        reinterpret_cast<const BYTE*>(buf.data()),
        (DWORD)(chars * sizeof(wchar_t)));
}

static bool ReadSz(HKEY key, const wchar_t* name, std::wstring& out)
{
    wchar_t buf[512]{};
    DWORD cb = sizeof(buf), type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &cb) != ERROR_SUCCESS)
        return false;
    if (type != REG_SZ && type != REG_EXPAND_SZ) return false;
    out = buf;
    return true;
}

static std::vector<DeviceInfo> EnumCaptureDevices()
{
    std::vector<DeviceInfo> result;
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool needUninit = SUCCEEDED(hr);

    IMMDeviceEnumerator* enumer = nullptr;
    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumer));
    if (FAILED(hr) || !enumer)
    {
        if (needUninit) CoUninitialize();
        return result;
    }

    IMMDeviceCollection* coll = nullptr;
    hr = enumer->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE | DEVICE_STATE_DISABLED | DEVICE_STATE_UNPLUGGED, &coll);
    if (SUCCEEDED(hr) && coll)
    {
        UINT count = 0;
        coll->GetCount(&count);
        for (UINT i = 0; i < count; ++i)
        {
            IMMDevice* dev = nullptr;
            if (FAILED(coll->Item(i, &dev)) || !dev) continue;

            DeviceInfo info;
            LPWSTR id = nullptr;
            if (SUCCEEDED(dev->GetId(&id)) && id)
            {
                // id looks like: {0.0.1.00000000}.{guid}
                std::wstring full = id;
                size_t dot = full.find(L".{");
                if (dot != std::wstring::npos)
                    info.guid = full.substr(dot + 1);
                else
                    info.guid = full;
                CoTaskMemFree(id);
            }

            DWORD state = 0;
            dev->GetState(&state);
            info.active = (state == DEVICE_STATE_ACTIVE);

            IPropertyStore* store = nullptr;
            if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &store)) && store)
            {
                PROPVARIANT var;
                PropVariantInit(&var);
                if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &var)) && var.vt == VT_LPWSTR)
                    info.name = var.pwszVal;
                PropVariantClear(&var);
                store->Release();
            }

            if (!info.guid.empty())
                result.push_back(std::move(info));
            dev->Release();
        }
        coll->Release();
    }
    enumer->Release();
    if (needUninit) CoUninitialize();
    return result;
}

static std::wstring FxPath(const std::wstring& deviceGuid)
{
    return std::wstring(kMmCapture) + L"\\" + deviceGuid + L"\\FxProperties";
}

static std::wstring DevicePath(const std::wstring& deviceGuid)
{
    return std::wstring(kMmCapture) + L"\\" + deviceGuid;
}

static std::wstring BackupPath(const std::wstring& deviceGuid)
{
    return std::wstring(kLeppRoot) + L"\\Devices\\" + deviceGuid;
}

static bool EnablePrivilege(LPCWSTR name)
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
        return false;

    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (!LookupPrivilegeValueW(nullptr, name, &tp.Privileges[0].Luid))
    {
        CloseHandle(token);
        return false;
    }
    BOOL ok = AdjustTokenPrivileges(token, FALSE, &tp, sizeof(tp), nullptr, nullptr);
    const DWORD err = GetLastError();
    CloseHandle(token);
    return ok && err != ERROR_NOT_ALL_ASSIGNED;
}

// MMDevices keys are owned by TrustedInstaller — take ownership + grant Admins full control.
static bool TakeKeyOwnership(const std::wstring& relativePath)
{
    EnablePrivilege(SE_TAKE_OWNERSHIP_NAME);
    EnablePrivilege(SE_RESTORE_NAME);
    EnablePrivilege(SE_BACKUP_NAME);

    const std::wstring objectName = L"MACHINE\\" + relativePath;

    PSID adminSid = nullptr;
    SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
    if (!AllocateAndInitializeSid(&ntAuth, 2,
        SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS,
        0, 0, 0, 0, 0, 0, &adminSid))
    {
        wprintf(L"AllocateAndInitializeSid failed: %lu\n", GetLastError());
        return false;
    }

    DWORD err = SetNamedSecurityInfoW(
        const_cast<LPWSTR>(objectName.c_str()), SE_REGISTRY_KEY,
        OWNER_SECURITY_INFORMATION, adminSid, nullptr, nullptr, nullptr);
    if (err != ERROR_SUCCESS)
    {
        // Key might not exist yet — not fatal for parent create path
        FreeSid(adminSid);
        return err == ERROR_FILE_NOT_FOUND;
    }

    EXPLICIT_ACCESSW ea{};
    ea.grfAccessPermissions = KEY_ALL_ACCESS;
    ea.grfAccessMode = GRANT_ACCESS;
    ea.grfInheritance = CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE;
    ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea.Trustee.TrusteeType = TRUSTEE_IS_GROUP;
    ea.Trustee.ptstrName = reinterpret_cast<LPWSTR>(adminSid);

    PACL acl = nullptr;
    err = SetEntriesInAclW(1, &ea, nullptr, &acl);
    if (err != ERROR_SUCCESS)
    {
        FreeSid(adminSid);
        wprintf(L"SetEntriesInAcl failed: %lu\n", err);
        return false;
    }

    err = SetNamedSecurityInfoW(
        const_cast<LPWSTR>(objectName.c_str()), SE_REGISTRY_KEY,
        DACL_SECURITY_INFORMATION, nullptr, nullptr, acl, nullptr);
    LocalFree(acl);
    FreeSid(adminSid);

    if (err != ERROR_SUCCESS)
    {
        wprintf(L"SetNamedSecurityInfo(DACL) on %s failed: %lu\n", relativePath.c_str(), err);
        return false;
    }
    return true;
}

static bool OpenFxKey(const std::wstring& deviceGuid, bool write, HKEY& out)
{
    out = nullptr;
    const std::wstring path = FxPath(deviceGuid);
    REGSAM access = write ? (KEY_READ | KEY_WRITE) : KEY_READ;

    LONG err = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, access | KEY_WOW64_64KEY, &out);
    if (err == ERROR_SUCCESS)
        return true;

    if (!write)
    {
        // list mode: try create/open without ownership (may fail silently for SFX display)
        err = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &out);
        return err == ERROR_SUCCESS;
    }

    // Take ownership of device key, then FxProperties (create if missing)
    wprintf(L"Taking ownership of MMDevices key (error was %ld)...\n", err);
    TakeKeyOwnership(DevicePath(deviceGuid));

    HKEY deviceKey = nullptr;
    err = RegCreateKeyExW(HKEY_LOCAL_MACHINE, DevicePath(deviceGuid).c_str(), 0, nullptr, 0,
        KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, nullptr, &deviceKey, nullptr);
    if (err != ERROR_SUCCESS)
    {
        // Retry after ownership again
        TakeKeyOwnership(DevicePath(deviceGuid));
        err = RegCreateKeyExW(HKEY_LOCAL_MACHINE, DevicePath(deviceGuid).c_str(), 0, nullptr, 0,
            KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, nullptr, &deviceKey, nullptr);
    }
    if (err != ERROR_SUCCESS)
    {
        wprintf(L"Cannot open device key: error %ld\n", err);
        return false;
    }

    HKEY fx = nullptr;
    err = RegCreateKeyExW(deviceKey, L"FxProperties", 0, nullptr, 0,
        KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, nullptr, &fx, nullptr);
    RegCloseKey(deviceKey);

    if (err != ERROR_SUCCESS)
    {
        TakeKeyOwnership(path);
        err = RegCreateKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, nullptr, 0,
            KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, nullptr, &fx, nullptr);
    }
    else
    {
        // Ensure we can write even if FxProperties existed with TI owner
        RegCloseKey(fx);
        fx = nullptr;
        TakeKeyOwnership(path);
        err = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0,
            KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, &fx);
    }

    if (err != ERROR_SUCCESS)
    {
        wprintf(L"Cannot open FxProperties (%s): error %ld\n", path.c_str(), err);
        wprintf(L"Tip: run PowerShell as Administrator, or check that the device key exists under MMDevices\\Audio\\Capture.\n");
        return false;
    }
    out = fx;
    return true;
}

static int CmdList()
{
    auto devices = EnumCaptureDevices();
    if (devices.empty())
    {
        wprintf(L"No capture devices found.\n");
        return 1;
    }

    wprintf(L"Capture devices:\n\n");
    for (size_t i = 0; i < devices.size(); ++i)
    {
        const auto& d = devices[i];
        std::wstring sfx = L"(none)";
        HKEY fx = nullptr;
        if (OpenFxKey(d.guid, false, fx))
        {
            std::wstring v;
            if (ReadSz(fx, kSfxKey, v)) sfx = v;
            RegCloseKey(fx);
        }
        wprintf(L"  [%zu] %s %s\n      GUID: %s\n      SFX:  %s\n\n",
            i, d.active ? L"[ACTIVE]" : L"[idle]  ",
            d.name.c_str(), d.guid.c_str(), sfx.c_str());
    }
    return 0;
}

static bool ResolveDevice(const wchar_t* arg, DeviceInfo& out)
{
    auto devices = EnumCaptureDevices();
    if (devices.empty()) return false;

    if (!arg || !*arg || _wcsicmp(arg, L"default") == 0)
    {
        for (auto& d : devices)
            if (d.active) { out = d; return true; }
        out = devices[0];
        return true;
    }

    if (iswdigit(arg[0]))
    {
        size_t idx = (size_t)_wtoi(arg);
        if (idx < devices.size()) { out = devices[idx]; return true; }
        return false;
    }

    std::wstring want = ToLower(arg);
    for (auto& d : devices)
    {
        if (ToLower(d.guid) == want) { out = d; return true; }
        if (ToLower(d.name).find(want) != std::wstring::npos) { out = d; return true; }
    }
    return false;
}

static void EnableUnsignedApo()
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kProtectedDgPath, 0, nullptr, 0,
        KEY_WRITE | KEY_WOW64_64KEY, nullptr, &key, nullptr) == ERROR_SUCCESS)
    {
        SetDword(key, kProtectedDgName, 1);
        RegCloseKey(key);
        wprintf(L"Set DisableProtectedAudioDG=1\n");
    }
}

static void StopStartService(SC_HANDLE scm, const wchar_t* name)
{
    SC_HANDLE svc = OpenServiceW(scm, name, SERVICE_STOP | SERVICE_START | SERVICE_QUERY_STATUS);
    if (!svc) return;
    SERVICE_STATUS st{};
    ControlService(svc, SERVICE_CONTROL_STOP, &st);
    for (int i = 0; i < 50; ++i)
    {
        QueryServiceStatus(svc, &st);
        if (st.dwCurrentState == SERVICE_STOPPED) break;
        Sleep(100);
    }
    StartServiceW(svc, 0, nullptr);
    CloseServiceHandle(svc);
}

static void RestartAudioService()
{
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return;

    // Audiosrv alone often leaves audiodg alive with a stale FX graph
    StopStartService(scm, L"Audiosrv");
    StopStartService(scm, L"AudioEndpointBuilder");

    // Ensure audiodg recycles
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE)
    {
        PROCESSENTRY32W pe{ sizeof(pe) };
        if (Process32FirstW(snap, &pe))
        {
            do
            {
                if (_wcsicmp(pe.szExeFile, L"audiodg.exe") == 0)
                {
                    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                    if (h)
                    {
                        TerminateProcess(h, 0);
                        CloseHandle(h);
                    }
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }

    StopStartService(scm, L"AudioEndpointBuilder");
    StopStartService(scm, L"Audiosrv");
    wprintf(L"Restarted Windows Audio stack (Audiosrv + audiodg).\n");
    CloseServiceHandle(scm);
}

static int CmdInstall(const wchar_t* arg)
{
    DeviceInfo dev;
    if (!ResolveDevice(arg, dev))
    {
        wprintf(L"Device not found. Use 'list'.\n");
        return 1;
    }

    wprintf(L"Installing UniteFx (CLSID 0AC3, Soundpad-compatible) on:\n  %s\n  %s\n",
        dev.name.c_str(), dev.guid.c_str());

    if (!PreflightCoCreate())
        return 1;

    EnableUnsignedApo();

    HKEY fx = nullptr;
    if (!OpenFxKey(dev.guid, true, fx))
        return 1;

    // Backup current SFX (skip if already our CLSID)
    std::wstring original;
    bool hadOriginal = ReadSz(fx, kSfxKey, original);
    if (hadOriginal && IsOurSfxClsid(original))
    {
        original.clear();
        hadOriginal = false;
    }

    HKEY bak = nullptr;
    const std::wstring bakPath = BackupPath(dev.guid);
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, bakPath.c_str(), 0, nullptr, 0,
        KEY_WRITE | KEY_WOW64_64KEY, nullptr, &bak, nullptr) == ERROR_SUCCESS)
    {
        if (hadOriginal)
            SetSz(bak, L"OriginalSfx", original.c_str());
        else
            SetSz(bak, L"OriginalSfx", L"");
        RegCloseKey(bak);
    }

    // Also write global Original-Apo for UniteFx wrap (if there was a previous APO)
    HKEY lepp = nullptr;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kLeppRoot, 0, nullptr, 0,
        KEY_WRITE | KEY_WOW64_64KEY, nullptr, &lepp, nullptr) == ERROR_SUCCESS)
    {
        if (hadOriginal && !original.empty() && !IsOurSfxClsid(original))
        {
            SetSz(lepp, L"Original-Apo", original.c_str());
            wprintf(L"Saved Original-Apo = %s\n", original.c_str());
        }
        DWORD zero = 0;
        float amp = 0.f;
        SetDword(lepp, L"FilterBlockVoice", zero);
        SetDword(lepp, L"LogLevel", 3);
        RegSetValueExW(lepp, L"MicAmpInDb", 0, REG_BINARY,
            reinterpret_cast<const BYTE*>(&amp), sizeof(amp));
        RegCloseKey(lepp);
    }

    const std::wstring unite = GuidToString(CLSID_UniteFxSfx);
    LONG err = SetSz(fx, kSfxKey, unite.c_str());
    if (err != ERROR_SUCCESS)
    {
        wprintf(L"Failed to write SFX CLSID: %ld\n", err);
        RegCloseKey(fx);
        return 1;
    }
    // CompositeFX chain: UniteFx first, then OEM APO (Realtek).
    // Stream=13 is the SDK stream slot; Endpoint=15 is what Realtek/Soundpad used on this mic.
    std::vector<std::wstring> chain;
    chain.push_back(unite);
    chain.push_back(kRealtekApoClsid);
    err = SetMultiSzList(fx, kCompositeStreamKey, chain);
    if (err != ERROR_SUCCESS)
        wprintf(L"Warning: CompositeFX Stream (13) write failed: %ld\n", err);
    else
        wprintf(L"Wrote PKEY_CompositeFX_StreamEffectClsid (13) = %s + Realtek\n", unite.c_str());
    err = SetMultiSzList(fx, kCompositeEndpointKey, chain);
    if (err != ERROR_SUCCESS)
        wprintf(L"Warning: CompositeFX Endpoint (15) write failed: %ld\n", err);
    else
        wprintf(L"Wrote PKEY_CompositeFX_EndpointEffectClsid (15) = %s + Realtek\n", unite.c_str());

    SetMultiSz(fx, kSfxModesKey, kDefaultMode);
    SetSz(fx, kFxAssociation, kKsNodeAny);
    SetDword(fx, kApplyToCapture, 1);
    SetDword(fx, kDisableSysFxKey, 0); // enable enhancements
    RegCloseKey(fx);

    wprintf(L"Wrote PKEY_FX_StreamEffectClsid = %s\n", unite.c_str());
    RestartAudioService();
    wprintf(L"Done. Speak into the mic / run InjectTest.exe 0 sine to verify.\n");
    return 0;
}

static int CmdUninstall(const wchar_t* arg)
{
    DeviceInfo dev;
    if (!ResolveDevice(arg, dev))
    {
        wprintf(L"Device not found. Use 'list'.\n");
        return 1;
    }

    wprintf(L"Uninstalling UniteFx from:\n  %s\n  %s\n", dev.name.c_str(), dev.guid.c_str());

    std::wstring original;
    HKEY bak = nullptr;
    const std::wstring bakPath = BackupPath(dev.guid);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, bakPath.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &bak) == ERROR_SUCCESS)
    {
        ReadSz(bak, L"OriginalSfx", original);
        RegCloseKey(bak);
    }

    HKEY fx = nullptr;
    if (!OpenFxKey(dev.guid, true, fx))
        return 1;

    if (!original.empty() && !IsOurSfxClsid(original))
    {
        SetSz(fx, kSfxKey, original.c_str());
        std::vector<std::wstring> chain;
        chain.push_back(original);
        chain.push_back(kRealtekApoClsid);
        SetMultiSzList(fx, kCompositeStreamKey, chain);
        SetMultiSzList(fx, kCompositeEndpointKey, chain);
        wprintf(L"Restored SFX = %s (+ Realtek in CompositeFX)\n", original.c_str());
    }
    else
    {
        RegDeleteValueW(fx, kSfxKey);
        RegDeleteValueW(fx, kCompositeStreamKey);
        SetMultiSz(fx, kCompositeEndpointKey, kRealtekApoClsid);
        RegDeleteValueW(fx, kSfxModesKey);
        wprintf(L"Removed UniteFx SFX; left Realtek CompositeFX endpoint.\n");
    }
    RegCloseKey(fx);

    RestartAudioService();
    wprintf(L"Done.\n");
    return 0;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc < 2)
    {
        wprintf(L"UniteFx EndpointAttach (run as Administrator)\n\n");
        wprintf(L"  EndpointAttach.exe list\n");
        wprintf(L"  EndpointAttach.exe install [default|index|guid|name]\n");
        wprintf(L"  EndpointAttach.exe uninstall [default|index|guid|name]\n");
        return 1;
    }

    if (_wcsicmp(argv[1], L"list") == 0)
        return CmdList();
    if (_wcsicmp(argv[1], L"install") == 0)
        return CmdInstall(argc >= 3 ? argv[2] : L"default");
    if (_wcsicmp(argv[1], L"uninstall") == 0)
        return CmdUninstall(argc >= 3 ? argv[2] : L"default");

    wprintf(L"Unknown command: %s\n", argv[1]);
    return 1;
}
