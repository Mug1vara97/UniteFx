#pragma once
#include "Common.h"

enum class LogLevel
{
    None = 0,
    Error = 1,
    Warn = 2,
    Info = 3,
    Debug = 4
};

class Logger
{
public:
    static Logger& Instance();

    void SetLevel(LogLevel level);
    LogLevel GetLevel() const;

    void Log(LogLevel level, const wchar_t* file, int line, const wchar_t* fmt, ...);

private:
    Logger();
    ~Logger();

    LogLevel m_level = LogLevel::Info;
    HANDLE m_mutex = nullptr;
    std::wstring m_path;
};

#define LOG_ERROR(fmt, ...) Logger::Instance().Log(LogLevel::Error,  __FUNCTIONW__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt, ...)  Logger::Instance().Log(LogLevel::Warn,   __FUNCTIONW__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_INFO(fmt, ...)  Logger::Instance().Log(LogLevel::Info,   __FUNCTIONW__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_DEBUG(fmt, ...) Logger::Instance().Log(LogLevel::Debug,  __FUNCTIONW__, __LINE__, fmt, ##__VA_ARGS__)
