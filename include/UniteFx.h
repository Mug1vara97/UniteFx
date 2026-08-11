#pragma once
#include "Common.h"
#include "Config.h"
#include "MemMapping.h"
#include "ApoBase.h"

// Primary APO: wraps original device APO and mixes host audio from shared memory.
// IPC/APOProcess aligned with Ghidra decompilation of Lib.dll 1.8.0.
class UniteFx :
    public ApoBase,
    public IAudioSystemEffects
{
public:
    UniteFx(const APO_REG_PROPERTIES* props);
    virtual ~UniteFx();

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    STDMETHODIMP Initialize(UINT32 cbDataSize, BYTE* pbyData) override;
    STDMETHODIMP IsInputFormatSupported(
        IAudioMediaType* pOutputFormat,
        IAudioMediaType* pRequestedInputFormat,
        IAudioMediaType** ppSupportedInputFormat) override;

    STDMETHODIMP LockForProcess(
        UINT32 u32NumInputConnections,
        APO_CONNECTION_DESCRIPTOR** ppInputConnections,
        UINT32 u32NumOutputConnections,
        APO_CONNECTION_DESCRIPTOR** ppOutputConnections) override;
    STDMETHODIMP UnlockForProcess() override;

    STDMETHODIMP_(void) APOProcess(
        UINT32 u32NumInputConnections,
        APO_CONNECTION_PROPERTY** ppInputConnections,
        UINT32 u32NumOutputConnections,
        APO_CONNECTION_PROPERTY** ppOutputConnections) override;

    static HRESULT CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv);

private:
    HRESULT InitializeOriginalApo(const GUID& originalClsid, UINT32 cbDataSize, BYTE* pbyData);
    HRESULT RegisterApoInstanceInMemMapping(const wchar_t* deviceId);
    void UnregisterApoInstanceInMemMapping();
    void SoundReceiverTask();
    void PullInjectChunk(); // Ghidra FUN_180067530
    void LogFormat(IAudioMediaType* inFmt, IAudioMediaType* outFmt);
    float MicGainLinear() const;

    LONG m_cRef = 1;

    IAudioProcessingObject* m_pOriginalApo = nullptr;
    IAudioProcessingObjectRT* m_pOriginalRt = nullptr;
    IAudioProcessingObjectConfiguration* m_pOriginalCfg = nullptr;

    UniteFxConfig m_config{};
    ConfigWatcher m_configWatcher;

    ApoInstanceMap m_instance{};
    std::wstring m_deviceId;

    // Events (Ghidra +0xD0 / +0xD8): wake receiver / ack host
    HANDLE m_callbackEvent = nullptr;        // Global\UniteFxCallback1.8.0<id>
    HANDLE m_controlCallbackEvent = nullptr; // Global\UniteFxControlCallback1.8.0<id>
    std::atomic<bool> m_soundRunning{ false };
    std::thread m_soundThread;

    // Inject queue (producer: SoundReceiver, consumer: APOProcess via PullInjectChunk)
    std::mutex m_queueMutex;
    std::vector<float> m_queue;          // pending floats from host
    std::vector<float> m_processBuf;     // one APO quantum scratch (channels*frames*8)
    UINT32 m_processCap = 0;             // capacity in floats
    UINT32 m_processPos = 0;             // read cursor
    bool m_processValid = false;

    UINT32 m_channels = 0;
    UINT32 m_sampleRate = 0;
    bool m_replaceMic = false; // FilterBlockVoice → memcpy inject over mic
};
