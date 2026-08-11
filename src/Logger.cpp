#include "Logger.h"
#include <stdio.h>
#include <stdarg.h>
#include <shlobj.h>

Logger& Logger::Instance()
{
    static Logger inst;
    return inst;
}

Logger::Logger()
{
    m_mutex = CreateMutexW(nullptr, FALSE, UNITEFX_LOGGER_MUTEX);

    wchar_t folder[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_COMMON_APPDATA, nullptr, 0, folder)))
    {
        m_path = folder;
        m_path += L"\\Leppsoft\\UniteFx\\";
        SHCreateDirectoryExW(nullptr, m_path.c_str(), nullptr);
        m_path += UNITEFX_LOG_FILE;
    }
    else
    {
        m_path = UNITEFX_LOG_FILE;
    }
}

Logger::~Logger()
{
    if (m_mutex) CloseHandle(m_mutex);
}

void Logger::SetLevel(LogLevel level) { m_level = level; }
LogLevel Logger::GetLevel() const { return m_level; }

void Logger::Log(LogLevel level, const wchar_t* /*file*/, int line, const wchar_t* fmt, ...)
{
    if (level == LogLevel::None || level > m_level) return;
    if (_wcsicmp(m_path.c_str(), L"NOLOG") == 0 || _wcsicmp(m_path.c_str(), L"nolog") == 0) return;

    const wchar_t* levelName = L"INFO";
    switch (level)
    {
    case LogLevel::Error: levelName = L"ERROR"; break;
    case LogLevel::Warn:  levelName = L"WARN"; break;
    case LogLevel::Debug: levelName = L"DEBUG"; break;
    default: break;
    }

    SYSTEMTIME st{};
    GetLocalTime(&st);

    wchar_t message[1024]{};
    va_list args;
    va_start(args, fmt);
    StringCchVPrintfW(message, 1024, fmt, args);
    va_end(args);

    wchar_t lineBuf[1400]{};
    StringCchPrintfW(lineBuf, 1400,
        L"[# %-5s | %04d-%02d-%02d | %02d:%02d:%02d.%03d | PID=%4d | ThreadId=%4d | :%d | %s]\r\n",
        levelName, st.wYear, st.wMonth, st.wDay,
        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
        GetCurrentProcessId(), GetCurrentThreadId(), line, message);

    if (m_mutex) WaitForSingleObject(m_mutex, 2000);
    FILE* f = nullptr;
    _wfopen_s(&f, m_path.c_str(), L"a+, ccs=UTF-8");
    if (f)
    {
        fputws(lineBuf, f);
        fclose(f);
    }
    if (m_mutex) ReleaseMutex(m_mutex);
}
