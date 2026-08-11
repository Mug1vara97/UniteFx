#include "ApoBase.h"

ApoBase::ApoBase(const APO_REG_PROPERTIES* props)
    : m_props(props)
{
    InitializeCriticalSection(&m_cs);
}

ApoBase::~ApoBase()
{
    DeleteCriticalSection(&m_cs);
}

STDMETHODIMP_(UINT32) ApoBase::CalcInputFrames(UINT32 u32OutputFrameCount)
{
    return u32OutputFrameCount;
}

STDMETHODIMP_(UINT32) ApoBase::CalcOutputFrames(UINT32 u32InputFrameCount)
{
    return u32InputFrameCount;
}

STDMETHODIMP ApoBase::LockForProcess(
    UINT32 u32NumInputConnections,
    APO_CONNECTION_DESCRIPTOR** ppInputConnections,
    UINT32 u32NumOutputConnections,
    APO_CONNECTION_DESCRIPTOR** ppOutputConnections)
{
    if (m_locked) return APOERR_APO_LOCKED;
    if (!m_initialized) return APOERR_NOT_INITIALIZED;
    if (u32NumInputConnections < 1 || u32NumOutputConnections < 1) return E_INVALIDARG;
    if (!ppInputConnections || !ppOutputConnections) return E_POINTER;
    if (!ppInputConnections[0] || !ppOutputConnections[0]) return E_POINTER;

    UNCOMPRESSEDAUDIOFORMAT fmt{};
    HRESULT hr = ppInputConnections[0]->pFormat->GetUncompressedAudioFormat(&fmt);
    if (FAILED(hr)) return hr;

    m_samplesPerFrame = fmt.dwSamplesPerFrame;
    m_bytesPerSample = fmt.dwBytesPerSampleContainer;
    m_validBits = fmt.dwValidBitsPerSample;
    m_framesPerSecond = fmt.fFramesPerSecond;
    m_locked = true;
    return S_OK;
}

STDMETHODIMP ApoBase::UnlockForProcess()
{
    if (!m_locked) return S_FALSE; // already unlocked
    m_locked = false;
    m_samplesPerFrame = 0;
    m_framesPerSecond = 0.f;
    return S_OK;
}

STDMETHODIMP ApoBase::Reset()
{
    return S_OK;
}

STDMETHODIMP ApoBase::GetLatency(HNSTIME* pTime)
{
    if (!pTime) return E_POINTER;
    *pTime = 0;
    return S_OK;
}

STDMETHODIMP ApoBase::GetRegistrationProperties(APO_REG_PROPERTIES** ppRegProps)
{
    if (!ppRegProps) return E_POINTER;
    if (!m_props) return E_UNEXPECTED;

    const SIZE_T bytes = sizeof(APO_REG_PROPERTIES) +
        (m_props->u32NumAPOInterfaces > 0 ? (m_props->u32NumAPOInterfaces - 1) * sizeof(IID) : 0);
    auto* copy = static_cast<APO_REG_PROPERTIES*>(CoTaskMemAlloc(bytes));
    if (!copy) return E_OUTOFMEMORY;
    memcpy(copy, m_props, bytes);
    *ppRegProps = copy;
    return S_OK;
}

STDMETHODIMP ApoBase::Initialize(UINT32 /*cbDataSize*/, BYTE* /*pbyData*/)
{
    if (m_initialized) return APOERR_ALREADY_INITIALIZED;
    m_initialized = true;
    return S_OK;
}

STDMETHODIMP ApoBase::IsInputFormatSupported(
    IAudioMediaType* /*pOutputFormat*/,
    IAudioMediaType* pRequestedInputFormat,
    IAudioMediaType** ppSupportedInputFormat)
{
    if (!pRequestedInputFormat) return E_POINTER;
    if (ppSupportedInputFormat)
    {
        *ppSupportedInputFormat = pRequestedInputFormat;
        pRequestedInputFormat->AddRef();
    }
    return S_OK;
}

STDMETHODIMP ApoBase::IsOutputFormatSupported(
    IAudioMediaType* /*pInputFormat*/,
    IAudioMediaType* pRequestedOutputFormat,
    IAudioMediaType** ppSupportedOutputFormat)
{
    if (!pRequestedOutputFormat) return E_POINTER;
    if (ppSupportedOutputFormat)
    {
        *ppSupportedOutputFormat = pRequestedOutputFormat;
        pRequestedOutputFormat->AddRef();
    }
    return S_OK;
}

STDMETHODIMP ApoBase::GetInputChannelCount(UINT32* pu32ChannelCount)
{
    if (!pu32ChannelCount) return E_POINTER;
    *pu32ChannelCount = m_samplesPerFrame;
    return S_OK;
}
