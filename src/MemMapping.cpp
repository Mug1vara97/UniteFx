#include "MemMapping.h"
#include "Logger.h"

namespace WinUtils
{
    static SECURITY_ATTRIBUTES g_sa{};
    static SECURITY_DESCRIPTOR g_sd{};
    static bool g_saInit = false;

    LPSECURITY_ATTRIBUTES GetOpenSa()
    {
        if (!g_saInit)
        {
            InitializeSecurityDescriptor(&g_sd, SECURITY_DESCRIPTOR_REVISION);
            SetSecurityDescriptorDacl(&g_sd, TRUE, nullptr, FALSE);
            g_sa.nLength = sizeof(SECURITY_ATTRIBUTES);
            g_sa.lpSecurityDescriptor = &g_sd;
            g_sa.bInheritHandle = TRUE;
            g_saInit = true;
        }
        return &g_sa;
    }

    std::wstring NameWithId(const wchar_t* base, UINT32 id)
    {
        wchar_t digits[16]{};
        _ultow_s(id, digits, 10);
        std::wstring out = base;
        out += digits;
        return out;
    }

    HRESULT MemMapView::CreateOrOpen(const wchar_t* name, SIZE_T size, bool create)
    {
        Close();
        m_size = size;

        m_mapping = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name);
        if (!m_mapping && create)
        {
            m_mapping = CreateFileMappingW(
                INVALID_HANDLE_VALUE, GetOpenSa(), PAGE_READWRITE,
                0, (DWORD)size, name);
            if (!m_mapping)
            {
                LOG_ERROR(L"Failed to create memory mapping file [Code=%x]", GetLastError());
                return HRESULT_FROM_WIN32(GetLastError());
            }
        }
        if (!m_mapping)
            return HRESULT_FROM_WIN32(GetLastError());

        m_view = MapViewOfFile(m_mapping, FILE_MAP_ALL_ACCESS, 0, 0, size);
        if (!m_view)
        {
            LOG_ERROR(L"Failed to map view of memory mapping file [Code=%x]", GetLastError());
            CloseHandle(m_mapping);
            m_mapping = nullptr;
            return HRESULT_FROM_WIN32(GetLastError());
        }
        return S_OK;
    }

    void MemMapView::Close()
    {
        if (m_view) { UnmapViewOfFile(m_view); m_view = nullptr; }
        if (m_mapping) { CloseHandle(m_mapping); m_mapping = nullptr; }
        m_size = 0;
    }
}

MemMappingRegister& MemMappingRegister::Instance()
{
    static MemMappingRegister inst;
    return inst;
}

HRESULT MemMappingRegister::EnsureCreated()
{
    if (!m_mutex)
    {
        m_mutex = CreateMutexW(WinUtils::GetOpenSa(), FALSE, UNITEFX_REG_MAP_MUTEX);
        if (!m_mutex) return HRESULT_FROM_WIN32(GetLastError());
    }

    if (!m_view.IsValid())
    {
        HRESULT hr = m_view.CreateOrOpen(UNITEFX_REG_MAP_OBJECT, sizeof(ApoRegisterMapping), true);
        if (FAILED(hr))
        {
            LOG_ERROR(L"APO mem map register was not created.");
            return hr;
        }
    }
    return S_OK;
}

HRESULT MemMappingRegister::RegisterApo(const wchar_t* deviceId, ApoInstanceMap& out)
{
    out.Close();
    HRESULT hr = EnsureCreated();
    if (FAILED(hr)) return hr;

    WaitForSingleObject(m_mutex, 1000);
    auto* map = reinterpret_cast<ApoRegisterMapping*>(m_view.Data());

    DWORD freeSlot = 0xFFFFFFFF;
    for (DWORD i = 0; i < UNITEFX_MAX_APO_INSTANCES; ++i)
    {
        if (map->inUse[i] == 0)
        {
            freeSlot = i;
            break;
        }
    }

    if (freeSlot == 0xFFFFFFFF)
    {
        ReleaseMutex(m_mutex);
        LOG_ERROR(L"Cannot register APO instance. The amount is limited to %d", UNITEFX_MAX_APO_INSTANCES);
        return E_FAIL;
    }

    const std::wstring mapName = WinUtils::NameWithId(UNITEFX_MAP_OBJECT, freeSlot);
    WinUtils::MemMapView audio;
    hr = audio.CreateOrOpen(mapName.c_str(), kApoAudioMapSize, true);
    if (FAILED(hr))
    {
        ReleaseMutex(m_mutex);
        return hr;
    }

    map->inUse[freeSlot] = 1;
    map->field1[freeSlot] = 1;
    map->field2[freeSlot] = 8;
    StringCchCopyW(map->deviceId[freeSlot], 0x80, deviceId ? deviceId : L"");

    HANDLE mapping = nullptr;
    void* view = nullptr;
    audio.Detach(mapping, view);

    out.mapping = mapping;
    out.view = reinterpret_cast<ApoAudioShared*>(view);
    out.id = freeSlot;
    ZeroMemory(out.view, sizeof(ApoAudioShared));

    ReleaseMutex(m_mutex);
    LOG_INFO(L"Registered APO instance with ID=%d", freeSlot);
    return S_OK;
}

void MemMappingRegister::UnregisterApo(DWORD id)
{
    if (id >= UNITEFX_MAX_APO_INSTANCES || !m_view.IsValid() || !m_mutex) return;
    WaitForSingleObject(m_mutex, 1000);
    auto* map = reinterpret_cast<ApoRegisterMapping*>(m_view.Data());
    map->inUse[id] = 0;
    map->field1[id] = 0;
    map->field2[id] = 0;
    map->deviceId[id][0] = L'\0';
    ReleaseMutex(m_mutex);
}
