#include "UniteFx.h"
#include "Logger.h"

namespace
{
    struct UniteFxRegBlob { APO_REG_PROPERTIES props; };
    UniteFxRegBlob g_UniteFxReg = {};
    bool g_UniteFxRegInit = false;

    const APO_REG_PROPERTIES* GetUniteFxRegProps()
    {
        if (!g_UniteFxRegInit)
        {
            g_UniteFxReg.props.clsid = CLSID_UniteFx;
            g_UniteFxReg.props.Flags = static_cast<APO_FLAG>(
                APO_FLAG_BITSPERSAMPLE_MUST_MATCH |
                APO_FLAG_INPLACE |
                APO_FLAG_SAMPLESPERFRAME_MUST_MATCH); // 0xE like Soundpad Lib.dll
            StringCchCopyW(g_UniteFxReg.props.szFriendlyName, 256, L"UniteFx");
            StringCchCopyW(g_UniteFxReg.props.szCopyrightInfo, 256, L"Copyright (C) 2016-2025 Leppsoft");
            g_UniteFxReg.props.u32MajorVersion = UNITEFX_VERSION_MAJOR;
            g_UniteFxReg.props.u32MinorVersion = UNITEFX_VERSION_MINOR;
            g_UniteFxReg.props.u32MinInputConnections = 1;
            g_UniteFxReg.props.u32MaxInputConnections = 1;
            g_UniteFxReg.props.u32MinOutputConnections = 1;
            g_UniteFxReg.props.u32MaxOutputConnections = 1;
            g_UniteFxReg.props.u32MaxInstances = ULONG_MAX;
            g_UniteFxReg.props.u32NumAPOInterfaces = 1;
            g_UniteFxReg.props.iidAPOInterfaceList[0] = __uuidof(IAudioProcessingObject);
            g_UniteFxRegInit = true;
        }
        return &g_UniteFxReg.props;
    }

    // APO_CONNECTION_PROPERTY.u32BufferFlags (APO_BUFFER_FLAGS)
    // BUFFER_VALID = 1, BUFFER_SILENT = 2
}

UniteFx::UniteFx(const APO_REG_PROPERTIES* props)
    : ApoBase(props)
{
    DllAddRef();
    LOG_INFO(L"UniteFx v%d.%d.%d", UNITEFX_VERSION_MAJOR, UNITEFX_VERSION_MINOR, UNITEFX_VERSION_PATCH);
    LOG_INFO(L"UniteFx::UniteFx");
    m_queue.reserve(48000 * 2);
}

UniteFx::~UniteFx()
{
    LOG_INFO(L"%s: ~UniteFx Begin", L"UniteFx");
    UnlockForProcess();
    m_configWatcher.Stop();

    if (m_pOriginalCfg) { m_pOriginalCfg->Release(); m_pOriginalCfg = nullptr; }
    if (m_pOriginalRt)  { m_pOriginalRt->Release();  m_pOriginalRt = nullptr; }
    if (m_pOriginalApo) { m_pOriginalApo->Release(); m_pOriginalApo = nullptr; }

    LOG_INFO(L"UniteFx::~UniteFx");
    LOG_INFO(L"%s: ~UniteFx End", L"UniteFx");
    DllRelease();
}

HRESULT UniteFx::CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv)
{
    // Audio engine must not aggregate us; log so a silent 0x80040110 is visible.
    if (pUnkOuter)
    {
        LOG_INFO(L"UniteFx::CreateInstance rejected aggregation (CLASS_E_NOAGGREGATION)");
        return CLASS_E_NOAGGREGATION;
    }
    auto* obj = new (std::nothrow) UniteFx(GetUniteFxRegProps());
    if (!obj) return E_OUTOFMEMORY;
    HRESULT hr = obj->QueryInterface(riid, ppv);
    obj->Release();
    return hr;
}

STDMETHODIMP UniteFx::QueryInterface(REFIID riid, void** ppv)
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

STDMETHODIMP_(ULONG) UniteFx::AddRef()  { return InterlockedIncrement(&m_cRef); }
STDMETHODIMP_(ULONG) UniteFx::Release()
{
    LONG c = InterlockedDecrement(&m_cRef);
    if (c == 0) delete this;
    return c;
}

float UniteFx::MicGainLinear() const
{
    return DbToLinear(m_config.micAmpInDb);
}

HRESULT UniteFx::InitializeOriginalApo(const GUID& originalClsid, UINT32 cbDataSize, BYTE* pbyData)
{
    LOG_INFO(L"Initialize original apo");
    LOG_INFO(L"UniteFx::InitializeOriginalApo");

    IAudioProcessingObject* apo = nullptr;
    HRESULT hr = CoCreateInstance(originalClsid, nullptr, CLSCTX_INPROC_SERVER,
        __uuidof(IAudioProcessingObject), reinterpret_cast<void**>(&apo));
    if (FAILED(hr) || !apo)
    {
        LOG_ERROR(L"Failed to init original apo [Line=%d, Code=%x]", __LINE__, hr);
        return hr;
    }

    hr = apo->Initialize(cbDataSize, pbyData);
    if (FAILED(hr))
    {
        LOG_ERROR(L"Failed to init original apo [Line=%d, Code=%x]", __LINE__, hr);
        apo->Release();
        return hr;
    }

    m_pOriginalApo = apo;
    apo->QueryInterface(__uuidof(IAudioProcessingObjectRT), reinterpret_cast<void**>(&m_pOriginalRt));
    apo->QueryInterface(__uuidof(IAudioProcessingObjectConfiguration), reinterpret_cast<void**>(&m_pOriginalCfg));
    LOG_INFO(L"Successfully created and initialized original APO");
    return S_OK;
}

STDMETHODIMP UniteFx::Initialize(UINT32 cbDataSize, BYTE* pbyData)
{
    LOG_INFO(L"Initialize(%d, %s)", cbDataSize, pbyData ? L"<data>" : L"null");
    LOG_INFO(L"UniteFx::Initialize");

    m_config = ConfigWatcher::ReadFromRegistry();
    m_replaceMic = m_config.filterBlockVoice;
    Logger::Instance().SetLevel(m_config.logLevel);
    m_configWatcher.Start(&m_config);

    GUID original = GUID_NULL;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, UNITEFX_REG_ROOT, 0, KEY_READ, &key) == ERROR_SUCCESS)
    {
        wchar_t clsidStr[128]{};
        DWORD cbSize = sizeof(clsidStr), type = 0;
        if (RegQueryValueExW(key, UNITEFX_REG_ORIGINAL_APO, nullptr, &type,
            reinterpret_cast<LPBYTE>(clsidStr), &cbSize) == ERROR_SUCCESS)
        {
            StringToGuid(clsidStr, original);
        }
        m_deviceId = L"default";
        RegCloseKey(key);
    }

    HRESULT hr = ApoBase::Initialize(cbDataSize, pbyData);
    if (FAILED(hr))
    {
        LOG_ERROR(L"Failed in Initialize [Code=%x]", hr);
        return hr;
    }

    if (original != GUID_NULL)
    {
        hr = InitializeOriginalApo(original, cbDataSize, pbyData);
        if (FAILED(hr))
            LOG_WARN(L"Continuing without original APO");
    }

    LOG_INFO(L"Initialize completed successfully");
    return S_OK;
}

STDMETHODIMP UniteFx::IsInputFormatSupported(
    IAudioMediaType* pOutputFormat,
    IAudioMediaType* pRequestedInputFormat,
    IAudioMediaType** ppSupportedInputFormat)
{
    LOG_INFO(L"UniteFx::IsInputFormatSupported");
    if (m_pOriginalApo)
    {
        HRESULT hr = m_pOriginalApo->IsInputFormatSupported(
            pOutputFormat, pRequestedInputFormat, ppSupportedInputFormat);
        if (FAILED(hr))
            LOG_ERROR(L"Input format is not supported by original apo [Code=%x]", hr);
        else
            LOG_INFO(L"Input format is supported");
        return hr;
    }
    return ApoBase::IsInputFormatSupported(pOutputFormat, pRequestedInputFormat, ppSupportedInputFormat);
}

void UniteFx::LogFormat(IAudioMediaType* inFmt, IAudioMediaType* outFmt)
{
    UNCOMPRESSEDAUDIOFORMAT inU{}, outU{};
    if (inFmt) inFmt->GetUncompressedAudioFormat(&inU);
    if (outFmt) outFmt->GetUncompressedAudioFormat(&outU);
    LOG_INFO(L"UniteFx::LogFormat");
    LOG_INFO(L"In/out format: Type=%04x/%04x, Channels=%d/%d, BitsPerSample=%d/%d, Samplerate=%.0f/%.0f",
        inU.guidFormatType.Data1 & 0xFFFF, outU.guidFormatType.Data1 & 0xFFFF,
        (int)inU.dwSamplesPerFrame, (int)outU.dwSamplesPerFrame,
        (int)inU.dwValidBitsPerSample, (int)outU.dwValidBitsPerSample,
        inU.fFramesPerSecond, outU.fFramesPerSecond);
}

HRESULT UniteFx::RegisterApoInstanceInMemMapping(const wchar_t* deviceId)
{
    LOG_INFO(L"Register APO instance in memory mapping (Device %s)", deviceId ? deviceId : L"");
    LOG_INFO(L"UniteFx::RegisterApoInstanceInMemMapping");

    HRESULT hr = MemMappingRegister::Instance().RegisterApo(deviceId, m_instance);
    if (FAILED(hr))
    {
        LOG_ERROR(L"Cannot register APO instance [Code=%x]", hr);
        return hr;
    }

    const DWORD id = m_instance.id;
    const auto cbName = WinUtils::NameWithId(UNITEFX_CB_NAME, id);
    const auto ctrlName = WinUtils::NameWithId(UNITEFX_CTRL_CB_NAME, id);

    m_callbackEvent = CreateEventExW(WinUtils::GetOpenSa(), cbName.c_str(),
        CREATE_EVENT_MANUAL_RESET, EVENT_ALL_ACCESS);
    m_controlCallbackEvent = CreateEventExW(WinUtils::GetOpenSa(), ctrlName.c_str(),
        CREATE_EVENT_MANUAL_RESET, EVENT_ALL_ACCESS);

    m_soundRunning = true;
    m_soundThread = std::thread(&UniteFx::SoundReceiverTask, this);

    LOG_INFO(L"APO[%d]%s", id, deviceId ? deviceId : L"");
    LOG_INFO(L"Registered APO instance with ID=%d", id);
    LOG_INFO(L"Register APO instance completed");
    return S_OK;
}

void UniteFx::UnregisterApoInstanceInMemMapping()
{
    LOG_INFO(L"%s: Unregister APO instance in memory mapping", L"UniteFx");
    LOG_INFO(L"UniteFx::UnregisterApoInstanceInMemMapping");

    if (m_soundRunning)
    {
        m_soundRunning = false;
        if (m_callbackEvent) SetEvent(m_callbackEvent);
        // also poke stop callback like original
        HANDLE stop = CreateEventExW(WinUtils::GetOpenSa(), UNITEFX_STOP_CB_NAME,
            CREATE_EVENT_MANUAL_RESET, EVENT_ALL_ACCESS);
        if (stop) { SetEvent(stop); CloseHandle(stop); }

        LOG_INFO(L"%s: Waiting for sound receiver thread to finish", L"UniteFx");
        if (m_soundThread.joinable()) m_soundThread.join();
        LOG_INFO(L"%s: Sound receiver thread finished", L"UniteFx");
    }

    LOG_INFO(L"%s: Waiting for config change listener to finish", L"UniteFx");
    m_configWatcher.Stop();

    if (m_callbackEvent) { CloseHandle(m_callbackEvent); m_callbackEvent = nullptr; }
    if (m_controlCallbackEvent) { CloseHandle(m_controlCallbackEvent); m_controlCallbackEvent = nullptr; }

    const DWORD id = m_instance.id;
    m_instance.Close();
    if (id != 0xFFFFFFFF)
        MemMappingRegister::Instance().UnregisterApo(id);

    LOG_INFO(L"Unregister APO instance completed");
}

void UniteFx::SoundReceiverTask()
{
    LOG_INFO(L"%s: Sound receiver thread started", L"UniteFx::SoundReceiverTask");

    const auto mutexName = WinUtils::NameWithId(UNITEFX_TRANSFER_MUTEX, m_instance.id);

    while (m_soundRunning)
    {
        DWORD wr = WaitForSingleObject(m_callbackEvent, INFINITE);
        if (!m_soundRunning) break;

        if (wr != WAIT_OBJECT_0)
        {
            if (wr != WAIT_TIMEOUT)
            {
                LOG_ERROR(L"%s: wait failed [Code = %x]", L"UniteFx::SoundReceiverTask", GetLastError());
                break;
            }
            continue;
        }

        ResetEvent(m_callbackEvent);

        HANDLE mtx = CreateMutexW(WinUtils::GetOpenSa(), FALSE, mutexName.c_str());
        if (!mtx)
        {
            LOG_ERROR(L"%s: Failed to open transfer mutex [Code=%x]", L"UniteFx::SoundReceiverTask", GetLastError());
            continue;
        }

        DWORD mw = WaitForSingleObject(mtx, 1000);
        if (mw == WAIT_TIMEOUT)
        {
            LOG_ERROR(L"%s: Failed to open transfer mutex [Code=%x]", L"UniteFx::SoundReceiverTask", ERROR_TIMEOUT);
            CloseHandle(mtx);
            continue;
        }

        ApoAudioShared* sh = m_instance.view;
        if (sh && sh->ready == 1)
        {
            UINT32 bytes = sh->byteCount;
            if (bytes > kApoAudioPayloadMax) bytes = kApoAudioPayloadMax;

            if (bytes > 0)
            {
                sh->field28 = 0;
                const UINT32 floats = bytes / sizeof(float);
                float* src = ApoAudioSamples(sh);

                {
                    std::lock_guard<std::mutex> lock(m_queueMutex);
                    // Only pull if queue has room for at least one process quantum
                    if (m_processCap == 0 || m_queue.size() < m_processCap)
                    {
                        m_queue.insert(m_queue.end(), src, src + floats);
                        sh->ready = 0;
                        LOG_DEBUG(L"%s: Received %d bytes", L"UniteFx::SoundReceiverTask", (int)bytes);
                    }
                }
            }
            else
            {
                sh->ready = 0;
            }
        }

        ReleaseMutex(mtx);
        CloseHandle(mtx);

        if (m_controlCallbackEvent)
            SetEvent(m_controlCallbackEvent);
    }

    LOG_INFO(L"%s: Sound receiver thread finished", L"UniteFx::SoundReceiverTask");
}

// Ghidra FUN_180067530 — refill processBuf from queue, signal callback for more data
void UniteFx::PullInjectChunk()
{
    std::lock_guard<std::mutex> lock(m_queueMutex);

    if (m_processCap == 0)
    {
        m_processValid = false;
        return;
    }

    if (m_processPos == 0 || m_processPos >= m_processCap)
    {
        if (m_queue.empty())
        {
            m_processValid = false;
            return;
        }

        m_processValid = true;
        m_processBuf.assign(m_processCap, 0.f);

        const size_t take = (std::min)(m_queue.size(), (size_t)m_processCap);
        memcpy(m_processBuf.data(), m_queue.data(), take * sizeof(float));
        m_queue.erase(m_queue.begin(), m_queue.begin() + take);
        m_processPos = 0;

        if (m_callbackEvent)
            SetEvent(m_callbackEvent);
    }
}

STDMETHODIMP UniteFx::LockForProcess(
    UINT32 u32NumInputConnections,
    APO_CONNECTION_DESCRIPTOR** ppInputConnections,
    UINT32 u32NumOutputConnections,
    APO_CONNECTION_DESCRIPTOR** ppOutputConnections)
{
    LOG_INFO(L"UniteFx::LockForProcess");

    if (m_pOriginalCfg)
    {
        HRESULT hr = m_pOriginalCfg->LockForProcess(
            u32NumInputConnections, ppInputConnections,
            u32NumOutputConnections, ppOutputConnections);
        if (FAILED(hr))
        {
            LOG_ERROR(L"Failed in LockForProcess of original apo [Code=%x]", hr);
            return hr;
        }
    }

    HRESULT hr = ApoBase::LockForProcess(
        u32NumInputConnections, ppInputConnections,
        u32NumOutputConnections, ppOutputConnections);
    if (FAILED(hr))
    {
        LOG_ERROR(L"Failed in LockForProcess [Code=%x]", hr);
        return hr;
    }

    if (u32NumInputConnections > 0 && ppInputConnections && ppInputConnections[0] && ppInputConnections[0]->pFormat)
    {
        UNCOMPRESSEDAUDIOFORMAT fmt{};
        ppInputConnections[0]->pFormat->GetUncompressedAudioFormat(&fmt);
        m_channels = fmt.dwSamplesPerFrame;
        m_sampleRate = (UINT32)fmt.fFramesPerSecond;
        LogFormat(ppInputConnections[0]->pFormat,
            (u32NumOutputConnections && ppOutputConnections && ppOutputConnections[0])
                ? ppOutputConnections[0]->pFormat : nullptr);
    }

    RegisterApoInstanceInMemMapping(m_deviceId.c_str());
    LOG_INFO(L"LockForProcess finished successfully");
    return S_OK;
}

STDMETHODIMP UniteFx::UnlockForProcess()
{
    LOG_INFO(L"UniteFx::UnlockForProcess");
    UnregisterApoInstanceInMemMapping();

    if (m_pOriginalCfg)
    {
        HRESULT hr = m_pOriginalCfg->UnlockForProcess();
        if (FAILED(hr))
        {
            LOG_ERROR(L"Failed in UnlockForProcess of original apo [Code=%x]", hr);
            return hr;
        }
    }

    HRESULT hr = ApoBase::UnlockForProcess();
    if (FAILED(hr))
    {
        LOG_ERROR(L"Failed in UnlockForProcess [Code=%x]", hr);
        return hr;
    }

    m_processBuf.clear();
    m_processCap = 0;
    m_processPos = 0;
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        m_queue.clear();
    }

    LOG_INFO(L"UnlockForProcess finished successfully");
    return S_OK;
}

STDMETHODIMP_(void) UniteFx::APOProcess(
    UINT32 u32NumInputConnections,
    APO_CONNECTION_PROPERTY** ppInputConnections,
    UINT32 u32NumOutputConnections,
    APO_CONNECTION_PROPERTY** ppOutputConnections)
{
    // 1) Original APO
    if (m_pOriginalRt)
    {
        m_pOriginalRt->APOProcess(
            u32NumInputConnections, ppInputConnections,
            u32NumOutputConnections, ppOutputConnections);
    }

    if (!u32NumInputConnections || !u32NumOutputConnections) return;
    if (!ppInputConnections || !ppOutputConnections) return;
    if (!ppInputConnections[0] || !ppOutputConnections[0]) return;

    auto* in = ppInputConnections[0];
    auto* out = ppOutputConnections[0];

    // Ghidra: only process BUFFER_VALID (1) or BUFFER_SILENT (2)
    if (in->u32BufferFlags != BUFFER_VALID && in->u32BufferFlags != BUFFER_SILENT)
        return;

    const UINT32 frames = in->u32ValidFrameCount;
    const UINT32 ch = m_channels ? m_channels : 1;
    const UINT32 count = frames * ch;
    if (count == 0) return;

    float* inBuf = reinterpret_cast<float*>(in->pBuffer);
    float* outBuf = reinterpret_cast<float*>(out->pBuffer);
    if (!inBuf || !outBuf) return;

    // Working pointer: prefer in-place; if original wrote elsewhere use out
    float* work = inBuf;
    bool zeroed = false;

    if (in->u32BufferFlags == BUFFER_SILENT)
    {
        memset(work, 0, count * sizeof(float));
        zeroed = true;
    }
    else if (m_pOriginalRt && outBuf != inBuf)
    {
        work = outBuf;
    }

    // Sync FilterBlockVoice from live config
    m_replaceMic = m_config.filterBlockVoice;

    // Allocate process scratch = channels * frames * 8 floats (Ghidra)
    if (m_instance.id != 0xFFFFFFFF)
    {
        if (m_processCap == 0)
        {
            m_processCap = count * 8;
            m_processBuf.assign(m_processCap, 0.f);
            m_processPos = 0;
        }

        PullInjectChunk();

        const float gain = MicGainLinear();
        const bool hasInject = m_processValid && (m_processPos + count <= m_processCap);

        if (!hasInject)
        {
            // No inject: apply mic gain only (skip if gain ~ 1)
            if (fabsf(gain - 1.0f) > 0.0001f)
            {
                for (UINT32 i = 0; i < count; ++i)
                    work[i] *= gain;
            }
        }
        else if (m_replaceMic)
        {
            // FilterBlockVoice: replace mic with inject
            memcpy(work, m_processBuf.data() + m_processPos, count * sizeof(float));
            m_processPos += count;
            zeroed = false;
        }
        else if (fabsf(gain - 1.0f) <= 0.0001f)
        {
            // Mix inject onto mic
            const float* inj = m_processBuf.data() + m_processPos;
            for (UINT32 i = 0; i < count; ++i)
                work[i] += inj[i];
            m_processPos += count;
        }
        else
        {
            // gain * mic + inject
            const float* inj = m_processBuf.data() + m_processPos;
            for (UINT32 i = 0; i < count; ++i)
                work[i] = work[i] * gain + inj[i];
            m_processPos += count;
        }
    }

    // Copy to output if needed
    if (work != outBuf)
        memcpy(outBuf, work, count * sizeof(float));

    // Propagate buffer flags (Ghidra LAB_1800674a7)
    if (in->u32BufferFlags != BUFFER_SILENT || zeroed)
        out->u32BufferFlags = in->u32BufferFlags;
    else
        out->u32BufferFlags = BUFFER_VALID;
    out->u32ValidFrameCount = frames;
}
