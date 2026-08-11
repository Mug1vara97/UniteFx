#pragma once
#include "Common.h"
#include <cstddef>

// Shared-memory helpers (WinUtils::MemMapView / CreateMemoryMappingFile)
namespace WinUtils
{
    class MemMapView
    {
    public:
        MemMapView() = default;
        ~MemMapView() { Close(); }

        MemMapView(const MemMapView&) = delete;
        MemMapView& operator=(const MemMapView&) = delete;

        HRESULT CreateOrOpen(const wchar_t* name, SIZE_T size, bool create);
        void Close();

        // Release ownership without closing (caller becomes responsible).
        void Detach(HANDLE& mapping, void*& view)
        {
            mapping = m_mapping;
            view = m_view;
            m_mapping = nullptr;
            m_view = nullptr;
            m_size = 0;
        }

        void* Data() const { return m_view; }
        HANDLE Mapping() const { return m_mapping; }
        SIZE_T Size() const { return m_size; }
        bool IsValid() const { return m_view != nullptr; }

    private:
        HANDLE m_mapping = nullptr;
        void* m_view = nullptr;
        SIZE_T m_size = 0;
    };

    LPSECURITY_ATTRIBUTES GetOpenSa();
    std::wstring NameWithId(const wchar_t* base, UINT32 id);
}

// Per-instance audio IPC  (Ghidra: size 0x40034)
constexpr SIZE_T  kApoAudioMapSize    = 0x40034;
constexpr UINT32  kApoAudioPayloadMax = 0x40000;

#pragma pack(push, 1)
struct ApoAudioShared
{
    BYTE   identity[0x28];
    DWORD  field28;
    DWORD  ready;
    DWORD  byteCount;
};

inline float* ApoAudioSamples(ApoAudioShared* m)
{
    return reinterpret_cast<float*>(reinterpret_cast<BYTE*>(m) + 0x34);
}

struct ApoRegisterMapping
{
    unsigned char inUse[UNITEFX_MAX_APO_INSTANCES];
    DWORD         field1[UNITEFX_MAX_APO_INSTANCES];
    DWORD         field2[UNITEFX_MAX_APO_INSTANCES];
    wchar_t       deviceId[UNITEFX_MAX_APO_INSTANCES][0x80];
};
#pragma pack(pop)

static_assert(sizeof(ApoRegisterMapping) == 0x14B4, "register map size");
static_assert(offsetof(ApoAudioShared, ready) == 0x2C, "ready offset");
static_assert(offsetof(ApoAudioShared, byteCount) == 0x30, "byteCount offset");

struct ApoInstanceMap
{
    HANDLE mapping = nullptr;
    ApoAudioShared* view = nullptr;
    DWORD id = 0xFFFFFFFF;

    void Close()
    {
        if (view) { UnmapViewOfFile(view); view = nullptr; }
        if (mapping) { CloseHandle(mapping); mapping = nullptr; }
        id = 0xFFFFFFFF;
    }
};

class MemMappingRegister
{
public:
    static MemMappingRegister& Instance();

    HRESULT EnsureCreated();
    HRESULT RegisterApo(const wchar_t* deviceId, ApoInstanceMap& out);
    void UnregisterApo(DWORD id);

private:
    MemMappingRegister() = default;
    WinUtils::MemMapView m_view;
    HANDLE m_mutex = nullptr;
};
