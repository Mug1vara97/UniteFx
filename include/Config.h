#pragma once
#include "Common.h"
#include "Logger.h"

struct UniteFxConfig
{
    bool  filterBlockVoice = false;
    float micAmpInDb = 0.0f;
    LogLevel logLevel = LogLevel::Info;
};

class ConfigWatcher
{
public:
    ConfigWatcher() = default;
    ~ConfigWatcher();

    void Start(UniteFxConfig* sharedConfig);
    void Stop();

    static UniteFxConfig ReadFromRegistry();

private:
    void ThreadMain();

    std::thread m_thread;
    std::atomic<bool> m_running{ false };
    HANDLE m_stopEvent = nullptr;
    UniteFxConfig* m_cfg = nullptr;
};
