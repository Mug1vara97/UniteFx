#pragma once
#include "Common.h"

class ClassFactory : public IClassFactory
{
public:
    ClassFactory(REFCLSID clsid);
    virtual ~ClassFactory() = default;

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    STDMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv) override;
    STDMETHODIMP LockServer(BOOL fLock) override;

private:
    LONG m_cRef = 1;
    CLSID m_clsid{};
};

HRESULT RegisterApoServer();
HRESULT UnregisterApoServer();
