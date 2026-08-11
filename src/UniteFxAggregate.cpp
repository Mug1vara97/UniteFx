#include "UniteFxAggregate.h"
#include "Logger.h"

namespace
{
    struct UniteFxAggRegBlob { APO_REG_PROPERTIES props; };
    UniteFxAggRegBlob g_AggReg = {};
    bool g_AggRegInit = false;

    const APO_REG_PROPERTIES* GetUniteFxAggRegProps()
    {
        if (!g_AggRegInit)
        {
            g_AggReg.props.clsid = CLSID_UniteFxAggregate;
            g_AggReg.props.Flags = APO_FLAG_DEFAULT;
            StringCchCopyW(g_AggReg.props.szFriendlyName, 256, L"UniteFxAggregate");
            StringCchCopyW(g_AggReg.props.szCopyrightInfo, 256, L"Copyright (C) 2016-2025 Leppsoft");
            g_AggReg.props.u32MajorVersion = UNITEFX_VERSION_MAJOR;
            g_AggReg.props.u32MinorVersion = UNITEFX_VERSION_MINOR;
            g_AggReg.props.u32MinInputConnections = 1;
            g_AggReg.props.u32MaxInputConnections = 1;
            g_AggReg.props.u32MinOutputConnections = 1;
            g_AggReg.props.u32MaxOutputConnections = 1;
            g_AggReg.props.u32MaxInstances = ULONG_MAX;
            g_AggReg.props.u32NumAPOInterfaces = 1;
            g_AggReg.props.iidAPOInterfaceList[0] = __uuidof(IAudioProcessingObject);
            g_AggRegInit = true;
        }
        return &g_AggReg.props;
    }
}

UniteFxAggregate::UniteFxAggregate(const APO_REG_PROPERTIES* props)
    : ApoBase(props)
{
    DllAddRef();
    LOG_INFO(L"UniteFxAggregate v%d.%d.%d", UNITEFX_VERSION_MAJOR, UNITEFX_VERSION_MINOR, UNITEFX_VERSION_PATCH);
    LOG_INFO(L"UniteFxAggregate::UniteFxAggregate");
    m_config = ConfigWatcher::ReadFromRegistry();
}

UniteFxAggregate::~UniteFxAggregate()
{
    LOG_INFO(L"~UniteFxAggregate");
    LOG_INFO(L"UniteFxAggregate::~UniteFxAggregate");
    DllRelease();
}

HRESULT UniteFxAggregate::CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv)
{
    if (pUnkOuter) return CLASS_E_NOAGGREGATION;
    auto* obj = new (std::nothrow) UniteFxAggregate(GetUniteFxAggRegProps());
    if (!obj) return E_OUTOFMEMORY;
    HRESULT hr = obj->QueryInterface(riid, ppv);
    obj->Release();
    return hr;
}

STDMETHODIMP UniteFxAggregate::QueryInterface(REFIID riid, void** ppv)
{
    if (!ppv) return E_POINTER;
    *ppv = nullptr;

    if (riid == IID_IUnknown ||
        riid == __uuidof(IAudioProcessingObject) ||
        riid == __uuidof(IAudioProcessingObjectRT) ||
        riid == __uuidof(IAudioProcessingObjectConfiguration))
    {
        *ppv = static_cast<IAudioProcessingObject*>(this);
    }
    else if (riid == __uuidof(IAudioSystemEffects))
    {
        *ppv = static_cast<IAudioSystemEffects*>(this);
    }
    else
    {
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) UniteFxAggregate::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

STDMETHODIMP_(ULONG) UniteFxAggregate::Release()
{
    LONG c = InterlockedDecrement(&m_cRef);
    if (c == 0) delete this;
    return c;
}

STDMETHODIMP UniteFxAggregate::Initialize(UINT32 cbDataSize, BYTE* pbyData)
{
    return ApoBase::Initialize(cbDataSize, pbyData);
}

STDMETHODIMP_(void) UniteFxAggregate::APOProcess(
    UINT32 u32NumInputConnections,
    APO_CONNECTION_PROPERTY** ppInputConnections,
    UINT32 u32NumOutputConnections,
    APO_CONNECTION_PROPERTY** ppOutputConnections)
{
    if (!u32NumInputConnections || !u32NumOutputConnections) return;
    if (!ppInputConnections || !ppOutputConnections) return;
    if (!ppInputConnections[0] || !ppOutputConnections[0]) return;

    auto* in = ppInputConnections[0];
    auto* out = ppOutputConnections[0];
    if (!in->pBuffer || !out->pBuffer) return;

    // Aggregate: pass-through (real graph may sum multiple connections).
    const UINT32 channels = GetSamplesPerFrame();
    const UINT32 bytes = in->u32ValidFrameCount * channels * sizeof(float);
    if (in->pBuffer != out->pBuffer)
        memcpy(reinterpret_cast<void*>(out->pBuffer), reinterpret_cast<const void*>(in->pBuffer), bytes);
    out->u32ValidFrameCount = in->u32ValidFrameCount;
}
