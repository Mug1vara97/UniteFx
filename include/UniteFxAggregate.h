#pragma once
#include "Common.h"
#include "Config.h"
#include "ApoBase.h"

class UniteFxAggregate :
    public ApoBase,
    public IAudioSystemEffects
{
public:
    UniteFxAggregate(const APO_REG_PROPERTIES* props);
    virtual ~UniteFxAggregate();

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    STDMETHODIMP Initialize(UINT32 cbDataSize, BYTE* pbyData) override;

    STDMETHODIMP_(void) APOProcess(
        UINT32 u32NumInputConnections,
        APO_CONNECTION_PROPERTY** ppInputConnections,
        UINT32 u32NumOutputConnections,
        APO_CONNECTION_PROPERTY** ppOutputConnections) override;

    static HRESULT CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv);

private:
    LONG m_cRef = 1;
    UniteFxConfig m_config{};
};
