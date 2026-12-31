
#pragma once

#include <mutex>
#include <fstream>
#include <sstream>

#include <Windows.h>

extern bool g_Log;
extern ::std::mutex g_logMutex;
extern ::std::wofstream g_logFile;
extern ::std::wstring g_logFilePath;
extern ::std::wstring g_logDirPath;

::std::wstring PrepareDate(const ::_SYSTEMTIME& Time);

class Log
{
public:
    explicit ::Log(bool Time = true,
        ::std::wofstream::openmode openMode = ::std::wofstream::out | ::std::wofstream::app) :
        m_Time(Time), m_openMode(openMode)
    {}
    ~Log()
    {
        if (!::g_Log)
        {
            return;
        }
        [[ maybe_unused ]] const ::std::lock_guard < ::std::mutex > Lock(::g_logMutex);
        static ::_SYSTEMTIME Time{};
        ::GetLocalTime(&Time);
        static ::std::wstring Date{};
        Date = ::PrepareDate(Time);
        const auto& Beg = ::g_logFilePath.cbegin();
        ::g_logFilePath.replace(Beg + ::g_logFilePath.find_last_of(L'('),
            Beg + ::g_logFilePath.find_last_of(L')') + 1, L"(" + Date + L")");
        ::g_logFile.open(::g_logFilePath, m_openMode);
        if (::g_logFile.is_open())
        {
            if (m_Time)
            {
                static wchar_t Buffer[32]{};
                ::_snwprintf_s(Buffer, ARRAYSIZE(Buffer), _TRUNCATE, L"[%ls @ %02u:%02u:%02u.%03u] ",
                    Date.c_str(), Time.wHour, Time.wMinute, Time.wSecond, Time.wMilliseconds);
                ::g_logFile << Buffer << m_Buffer.str();
                ::g_logFile.close();
                return;
            }
            ::g_logFile << m_Buffer.str();
            ::g_logFile.close();
        }
    }
    template < typename Type >
    auto& operator << (const Type& Value)
    {
        if (!::g_Log)
        {
            return *this;
        }
        m_Buffer << Value;
        return *this;
    }
private:
    bool m_Time = true;
    ::std::wostringstream m_Buffer{};
    ::std::wofstream::openmode m_openMode = ::std::wofstream::out | ::std::wofstream::app;
};
