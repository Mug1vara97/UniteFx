#pragma once
#include "Common.h"

// Minimal stand-in for Microsoft's CBaseAudioProcessingObject (avoids ATL / audiomediatypecrt).
class ApoBase :
    public IAudioProcessingObject,
    public IAudioProcessingObjectRT,
    public IAudioProcessingObjectConfiguration
{
public:
    explicit ApoBase(const APO_REG_PROPERTIES* props);
    virtual ~ApoBase();

    // IAudioProcessingObjectRT
    STDMETHOD_(void, APOProcess)(
        UINT32 u32NumInputConnections,
        APO_CONNECTION_PROPERTY** ppInputConnections,
        UINT32 u32NumOutputConnections,
        APO_CONNECTION_PROPERTY** ppOutputConnections) = 0;
    STDMETHOD_(UINT32, CalcInputFrames)(UINT32 u32OutputFrameCount) override;
    STDMETHOD_(UINT32, CalcOutputFrames)(UINT32 u32InputFrameCount) override;

    // IAudioProcessingObjectConfiguration
    STDMETHOD(LockForProcess)(
        UINT32 u32NumInputConnections,
        APO_CONNECTION_DESCRIPTOR** ppInputConnections,
        UINT32 u32NumOutputConnections,
        APO_CONNECTION_DESCRIPTOR** ppOutputConnections) override;
    STDMETHOD(UnlockForProcess)() override;

    // IAudioProcessingObject
    STDMETHOD(Reset)() override;
    STDMETHOD(GetLatency)(HNSTIME* pTime) override;
    STDMETHOD(GetRegistrationProperties)(APO_REG_PROPERTIES** ppRegProps) override;
    STDMETHOD(Initialize)(UINT32 cbDataSize, BYTE* pbyData) override;
    STDMETHOD(IsInputFormatSupported)(
        IAudioMediaType* pOutputFormat,
        IAudioMediaType* pRequestedInputFormat,
        IAudioMediaType** ppSupportedInputFormat) override;
    STDMETHOD(IsOutputFormatSupported)(
        IAudioMediaType* pInputFormat,
        IAudioMediaType* pRequestedOutputFormat,
        IAudioMediaType** ppSupportedOutputFormat) override;
    STDMETHOD(GetInputChannelCount)(UINT32* pu32ChannelCount) override;

protected:
    UINT32 GetSamplesPerFrame() const { return m_samplesPerFrame; }
    UINT32 GetBytesPerSampleContainer() const { return m_bytesPerSample; }
    FLOAT32 GetFramesPerSecond() const { return m_framesPerSecond; }

    bool m_locked = false;
    bool m_initialized = false;
    const APO_REG_PROPERTIES* m_props = nullptr;
    CRITICAL_SECTION m_cs{};

    UINT32 m_samplesPerFrame = 0;
    UINT32 m_bytesPerSample = 4;
    UINT32 m_validBits = 32;
    FLOAT32 m_framesPerSecond = 0.f;
};
