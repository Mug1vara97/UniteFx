#include "Config.h"
#include "Logger.h"

UniteFxConfig ConfigWatcher::ReadFromRegistry()
{
    UniteFxConfig cfg{};
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, UNITEFX_REG_ROOT, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return cfg;

    DWORD type = 0;
    DWORD cbSize = sizeof(DWORD);
    DWORD value = 0;
    if (RegQueryValueExW(key, UNITEFX_REG_FILTER_BLOCK, nullptr, &type, reinterpret_cast<LPBYTE>(&value), &cbSize) == ERROR_SUCCESS)
        cfg.filterBlockVoice = value != 0;

    cbSize = sizeof(DWORD);
    value = 0;
    if (RegQueryValueExW(key, UNITEFX_REG_LOG_LEVEL, nullptr, &type, reinterpret_cast<LPBYTE>(&value), &cbSize) == ERROR_SUCCESS)
        cfg.logLevel = static_cast<LogLevel>(value);

    cbSize = sizeof(float);
    float amp = 0.f;
    if (RegQueryValueExW(key, UNITEFX_REG_MIC_AMP, nullptr, &type, reinterpret_cast<LPBYTE>(&amp), &cbSize) == ERROR_SUCCESS)
        cfg.micAmpInDb = amp;

    RegCloseKey(key);
    return cfg;
}

ConfigWatcher::~ConfigWatcher()
{
    Stop();
}

void ConfigWatcher::Start(UniteFxConfig* sharedConfig)
{
    Stop();
    m_cfg = sharedConfig;
    m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    m_running = true;
    m_thread = std::thread(&ConfigWatcher::ThreadMain, this);
}

void ConfigWatcher::Stop()
{
    if (!m_running) return;
    m_running = false;
    if (m_stopEvent) SetEvent(m_stopEvent);
    if (m_thread.joinable()) m_thread.join();
    if (m_stopEvent) { CloseHandle(m_stopEvent); m_stopEvent = nullptr; }
}

void ConfigWatcher::ThreadMain()
{
    LOG_INFO(L"%s: Config change listener thread started", L"UniteFx::ConfigChangeListenerTask");

    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, UNITEFX_REG_ROOT, 0, KEY_NOTIFY | KEY_READ, &key) != ERROR_SUCCESS)
    {
        LOG_WARN(L"%s: Finishing config change listener thread, because registry key %s is not accessible",
            L"UniteFx::ConfigChangeListenerTask", UNITEFX_REG_ROOT);
        return;
    }

    HANDLE notifyEvent = CreateEventW(nullptr, FALSE, FALSE, UNITEFX_CONFIG_CHANGE_EVT);
    HANDLE waits[2] = { m_stopEvent, notifyEvent };

    while (m_running)
    {
        RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET, notifyEvent, TRUE);
        DWORD wr = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
        if (wr == WAIT_OBJECT_0) break;
        if (wr == WAIT_FAILED)
        {
            LOG_ERROR(L"%s: Config change listener thread wait failed [Code=%x]",
                L"UniteFx::ConfigChangeListenerTask", GetLastError());
            break;
        }

        if (m_cfg)
        {
            auto fresh = ReadFromRegistry();
            if (fresh.filterBlockVoice != m_cfg->filterBlockVoice)
            {
                m_cfg->filterBlockVoice = fresh.filterBlockVoice;
                LOG_INFO(L"Changed filter block voice to %s", fresh.filterBlockVoice ? L"true" : L"false");
            }
            if (fresh.logLevel != m_cfg->logLevel)
            {
                m_cfg->logLevel = fresh.logLevel;
                Logger::Instance().SetLevel(fresh.logLevel);
                LOG_INFO(L"Changed log level to %d", (int)fresh.logLevel);
            }
            if (fabsf(fresh.micAmpInDb - m_cfg->micAmpInDb) > 0.001f)
            {
                m_cfg->micAmpInDb = fresh.micAmpInDb;
                LOG_INFO(L"Changed mic amp to %.2f", fresh.micAmpInDb);
            }
        }
    }

    if (notifyEvent) CloseHandle(notifyEvent);
    RegCloseKey(key);
    LOG_INFO(L"%s: Config change listener thread finished", L"UniteFx::ConfigChangeListenerTask");
}
