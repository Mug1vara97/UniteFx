// CaptureHold — open WASAPI shared capture on a device so audiodg loads the SFX APO.
// Usage: CaptureHold.exe [index|guid]   (default: 0)
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <stdio.h>
#include <string>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

struct DeviceInfo
{
    std::wstring id;   // full IMMDevice id
    std::wstring name;
};

static std::vector<DeviceInfo> EnumCapture()
{
    std::vector<DeviceInfo> out;
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator), (void**)&en)) || !en)
        return out;

    IMMDeviceCollection* col = nullptr;
    if (FAILED(en->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &col)) || !col)
    {
        en->Release();
        return out;
    }

    UINT n = 0;
    col->GetCount(&n);
    for (UINT i = 0; i < n; ++i)
    {
        IMMDevice* d = nullptr;
        if (FAILED(col->Item(i, &d)) || !d) continue;
        DeviceInfo info;
        LPWSTR id = nullptr;
        if (SUCCEEDED(d->GetId(&id)) && id)
        {
            info.id = id;
            CoTaskMemFree(id);
        }
        IPropertyStore* ps = nullptr;
        if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps)) && ps)
        {
            PROPVARIANT v;
            PropVariantInit(&v);
            if (SUCCEEDED(ps->GetValue(PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR)
                info.name = v.pwszVal;
            PropVariantClear(&v);
            ps->Release();
        }
        if (!info.id.empty())
            out.push_back(std::move(info));
        d->Release();
    }
    col->Release();
    en->Release();
    return out;
}

int wmain(int argc, wchar_t** argv)
{
    HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(coHr) && coHr != RPC_E_CHANGED_MODE)
    {
        wprintf(L"CoInitializeEx failed: 0x%08lx\n", coHr);
        return 1;
    }
    setvbuf(stdout, nullptr, _IONBF, 0);

    auto devices = EnumCapture();
    if (devices.empty())
    {
        wprintf(L"No active capture devices.\n");
        return 1;
    }

    int index = 0;
    if (argc >= 2)
        index = _wtoi(argv[1]);
    if (index < 0 || index >= (int)devices.size())
    {
        wprintf(L"Bad index. Active devices:\n");
        for (size_t i = 0; i < devices.size(); ++i)
            wprintf(L"  [%zu] %s\n", i, devices[i].name.c_str());
        return 1;
    }

    const auto& pick = devices[(size_t)index];
    wprintf(L"Opening capture [%d] %s\n%s\n", index, pick.name.c_str(), pick.id.c_str());

    IMMDeviceEnumerator* en = nullptr;
    IMMDevice* dev = nullptr;
    IAudioClient* client = nullptr;
    IAudioCaptureClient* cap = nullptr;
    WAVEFORMATEX* mix = nullptr;

    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator), (void**)&en);
    if (FAILED(hr)) { wprintf(L"Enumerator failed: 0x%08lx\n", hr); return 1; }

    hr = en->GetDevice(pick.id.c_str(), &dev);
    if (FAILED(hr) || !dev) { wprintf(L"GetDevice failed: 0x%08lx\n", hr); return 1; }

    hr = dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&client);
    if (FAILED(hr) || !client) { wprintf(L"Activate failed: 0x%08lx\n", hr); return 1; }

    hr = client->GetMixFormat(&mix);
    if (FAILED(hr) || !mix) { wprintf(L"GetMixFormat failed: 0x%08lx\n", hr); return 1; }

    const REFERENCE_TIME buf = 10000000; // 1s
    hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, buf, 0, mix, nullptr);
    if (FAILED(hr)) { wprintf(L"Initialize failed: 0x%08lx\n", hr); return 1; }

    hr = client->GetService(__uuidof(IAudioCaptureClient), (void**)&cap);
    if (FAILED(hr) || !cap) { wprintf(L"GetService failed: 0x%08lx\n", hr); return 1; }

    hr = client->Start();
    if (FAILED(hr)) { wprintf(L"Start failed: 0x%08lx\n", hr); return 1; }

    wprintf(L"Capture running (mix %u Hz, %u ch). APO should load now.\n",
        mix->nSamplesPerSec, mix->nChannels);
    wprintf(L"Check log, then run InjectTest.exe %d sine\nCtrl+C to stop.\n", index);

    for (;;)
    {
        Sleep(50);
        UINT32 packet = 0;
        if (SUCCEEDED(cap->GetNextPacketSize(&packet)))
        {
            while (packet > 0)
            {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                if (FAILED(cap->GetBuffer(&data, &frames, &flags, nullptr, nullptr)))
                    break;
                cap->ReleaseBuffer(frames);
                if (FAILED(cap->GetNextPacketSize(&packet)))
                    break;
            }
        }
    }
}
