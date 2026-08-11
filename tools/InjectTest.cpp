// InjectTest — write a sine into UniteFx shared memory (host side of IPC).
// Usage: InjectTest.exe <apoId> [sine|silence] [sampleRate]
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <string>

#pragma pack(push, 1)
struct ApoAudioShared
{
    BYTE   identity[0x28];
    DWORD  field28;
    DWORD  ready;
    DWORD  byteCount;
};
#pragma pack(pop)

static constexpr SIZE_T kMapSize = 0x40034;
static constexpr UINT32 kMaxPayload = 0x40000;

static std::wstring NameWithId(const wchar_t* base, UINT32 id)
{
    wchar_t digits[16]{};
    _ultow_s(id, digits, 10);
    return std::wstring(base) + digits;
}

int wmain(int argc, wchar_t** argv)
{
    UINT32 id = 0;
    bool sine = true;
    UINT32 sr = 48000;
    if (argc >= 2) id = (UINT32)_wtoi(argv[1]);
    if (argc >= 3 && _wcsicmp(argv[2], L"silence") == 0) sine = false;
    if (argc >= 4) sr = (UINT32)_wtoi(argv[3]);

    const auto mapName = NameWithId(L"Global\\UniteFxMappingObject1.8.0", id);
    const auto mtxName = NameWithId(L"Global\\UniteFxTransferMutex1.8.0", id);
    const auto cbName  = NameWithId(L"Global\\UniteFxCallback1.8.0", id);

    HANDLE mapping = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, mapName.c_str());
    if (!mapping)
    {
        wprintf(L"OpenFileMapping(%s) failed: %lu\n(Create APO instance / LockForProcess first)\n",
            mapName.c_str(), GetLastError());
        return 1;
    }

    auto* view = reinterpret_cast<ApoAudioShared*>(
        MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, kMapSize));
    if (!view)
    {
        wprintf(L"MapViewOfFile failed: %lu\n", GetLastError());
        return 1;
    }

    HANDLE mtx = CreateMutexW(nullptr, FALSE, mtxName.c_str());
    HANDLE cb  = OpenEventW(EVENT_MODIFY_STATE | SYNCHRONIZE, FALSE, cbName.c_str());

    wprintf(L"Injecting into %s (id=%u, %s @ %u Hz). Ctrl+C to stop.\n",
        mapName.c_str(), id, sine ? L"sine" : L"silence", sr);

    const UINT32 channels = 2;
    const UINT32 framesPerChunk = 480; // 10ms @ 48k
    const UINT32 floats = framesPerChunk * channels;
    const UINT32 bytes = floats * sizeof(float);
    double phase = 0.0;
    const double step = 2.0 * 3.141592653589793 * 440.0 / (double)sr;

    for (;;)
    {
        // Wait until APO consumed previous chunk (ready cleared) or timeout
        for (int i = 0; i < 100 && view->ready == 1; ++i)
            Sleep(1);

        WaitForSingleObject(mtx, 1000);
        float* samples = reinterpret_cast<float*>(reinterpret_cast<BYTE*>(view) + 0x34);
        for (UINT32 i = 0; i < floats; i += channels)
        {
            float s = sine ? (float)(0.2 * sin(phase)) : 0.f;
            phase += step;
            if (phase > 2 * 3.141592653589793) phase -= 2 * 3.141592653589793;
            samples[i] = s;
            samples[i + 1] = s;
        }
        view->byteCount = bytes;
        view->field28 = 0;
        view->ready = 1;
        ReleaseMutex(mtx);

        if (cb) SetEvent(cb);
        Sleep(10);
    }
}
