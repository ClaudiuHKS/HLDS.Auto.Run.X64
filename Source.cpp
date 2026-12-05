
#include "nlohmann/json.hpp"

#include <mutex>
#include <thread>
#include <fstream>
#include <iostream>

#include <Windows.h>
#include <winternl.h>
#include <ShlObj.h>

constexpr wchar_t kSvcName[] = L"HLDS.Auto.Run.X64";
constexpr wchar_t kSvcFolderName[] = L"HLDS.Auto.Run.X64";
constexpr wchar_t kSvcDisplayName[] = L"HLDS.Auto.Run.X64";
constexpr wchar_t kSvcCompanyName[] = L"Hattrick Industries®";
constexpr wchar_t kSvcLogFileName[] = L"HLDS.Auto.Run.X64.LOG";
constexpr wchar_t kSvcCfgFileName[] = L"HLDS.Auto.Run.X64.INI";
constexpr wchar_t kSvcExeFileName[] = L"HLDS.Auto.Run.X64.EXE";

::_SERVICE_STATUS g_Status{};
::SERVICE_STATUS_HANDLE__* g_statusHandle = nullptr;
::std::atomic < bool > g_Stopping{ false, };
::std::wstring g_logFilePath{};
::std::wofstream g_logFile{};
::nlohmann::json g_jsonCfg{};
::std::mutex g_logMutex{};
bool g_Log = false;

class Log
{
public:
    explicit ::Log
    (bool Time = true, ::std::wofstream::openmode openMode = ::std::wofstream::out | ::std::wofstream::app) :
        m_openMode(openMode), m_Time(Time)
    {}
    ~Log()
    {
        if (!::g_Log)
        {
            return;
        }
        ::std::lock_guard < ::std::mutex > Lock(::g_logMutex);
        ::g_logFile.open(::g_logFilePath, m_openMode);
        if (::g_logFile.is_open())
        {
            if (m_Time)
            {
                static char Buffer[32]{};
                static ::_SYSTEMTIME sysTime{};
                ::GetLocalTime(&sysTime);
                ::sprintf_s(Buffer, sizeof Buffer, "[%04u-%02u-%02u @ %02u:%02u:%02u.%03u] ",
                    sysTime.wYear, sysTime.wMonth, sysTime.wDay, sysTime.wHour, sysTime.wMinute,
                    sysTime.wSecond, sysTime.wMilliseconds);
                ::g_logFile << Buffer;
            }
            ::g_logFile << m_Buffer.str();
            ::g_logFile.close();
        }
    }
    template < typename Type >
    ::Log& operator << (const Type& Value)
    {
        if (!::g_Log)
        {
            return *this;
        }
        m_Buffer << Value;
        return *this;
    }
    ::std::wostringstream m_Buffer{};
    ::std::wofstream::openmode m_openMode = ::std::wofstream::out | ::std::wofstream::app;
    bool m_Time = true;
};

::std::wstring WidenString(const std::string& Classic)
{
    if (Classic.empty())
    {
        return {};
    }
    const auto Size = static_cast <int> (Classic.size());
    const auto Needed = ::MultiByteToWideChar(CP_UTF8, 0, Classic.data(), Size, nullptr, 0);
    if (Needed < 1)
    {
        return {};
    }
    ::std::wstring Wide(static_cast <::size_t>(Needed), L'\000');
    const auto Converted = ::MultiByteToWideChar(CP_UTF8, 0, Classic.data(), Size, Wide.data(), Needed);
    if (Converted < 1)
    {
        return {};
    }
    return Wide;
}

::std::wstring WideJson(const char* Key)
{
    return ::WidenString(::g_jsonCfg[Key].get_ref < const ::std::string& >());
}

::_SYSTEM_BASICPROCESS_INFORMATION* InternEnumBasicProcs()
{
    static bool Once = false;
    static ::std::vector < unsigned char > Info{};
    static ::_SYSTEM_BASICPROCESS_INFORMATION* sysBasicProcInfo = nullptr;
    static unsigned long Size = 0, realSize = 0;
    sysBasicProcInfo = (::_SYSTEM_BASICPROCESS_INFORMATION*)Info.data();
    if (false == Once)
    {
        Size = (unsigned long)(Info.size());
        Once = true;
    }
    if (NT_SUCCESS(::NtQuerySystemInformation(::SystemBasicProcessInformation, sysBasicProcInfo, Size, &realSize)))
    {
        sysBasicProcInfo = (::_SYSTEM_BASICPROCESS_INFORMATION*)
            ((unsigned long long) sysBasicProcInfo + sysBasicProcInfo->NextEntryOffset);
        return sysBasicProcInfo;
    }
    if (realSize > Size)
    {
        Info.resize(realSize);
        Size = realSize;
        sysBasicProcInfo = (::_SYSTEM_BASICPROCESS_INFORMATION*)Info.data();
        if (NT_SUCCESS(::NtQuerySystemInformation(::SystemBasicProcessInformation, sysBasicProcInfo, Size, &realSize)))
        {
            sysBasicProcInfo = (::_SYSTEM_BASICPROCESS_INFORMATION*)
                ((unsigned long long) sysBasicProcInfo + sysBasicProcInfo->NextEntryOffset);
            return sysBasicProcInfo;
        }
        if (realSize > Size)
        {
            Info.resize(realSize);
            Size = realSize;
        }
    }
    return nullptr;
}

bool IsProcStillRunning(void* Proc)
{
    return ::WaitForSingleObject(Proc, 0) == WAIT_TIMEOUT;
}

bool IsProcRunning(const wchar_t* Name, bool canSkip, unsigned long sleepMsec)
{
    auto sysBasicProcInfo = ::InternEnumBasicProcs();
    if (nullptr == sysBasicProcInfo)
    {
        return false;
    }
    while (canSkip ? !::g_Stopping.load() : true)
    {
        const auto imageName = sysBasicProcInfo->ImageName.Buffer;
        if (!imageName || 0 == *imageName)
        {
            if (0 == sysBasicProcInfo->NextEntryOffset)
            {
                return false;
            }
            sysBasicProcInfo = (::_SYSTEM_BASICPROCESS_INFORMATION*)
                ((unsigned long long) sysBasicProcInfo + sysBasicProcInfo->NextEntryOffset);
            if (sleepMsec > 0)
            {
                ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
            }
            continue;
        }
        if (0 == ::_wcsicmp(imageName, Name))
        {
            return true;
        }
        if (0 == sysBasicProcInfo->NextEntryOffset)
        {
            return false;
        }
        sysBasicProcInfo = (::_SYSTEM_BASICPROCESS_INFORMATION*)
            ((unsigned long long) sysBasicProcInfo + sysBasicProcInfo->NextEntryOffset);
        if (sleepMsec > 0)
        {
            ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
        }
    }
    return false;
}

void TerminateProc(const wchar_t* Name)
{
    auto sysBasicProcInfo = ::InternEnumBasicProcs();
    if (nullptr == sysBasicProcInfo)
    {
        return;
    }
    while (true)
    {
        const auto imageName = sysBasicProcInfo->ImageName.Buffer;
        if (!imageName || 0 == *imageName)
        {
            if (0 == sysBasicProcInfo->NextEntryOffset)
            {
                return;
            }
            sysBasicProcInfo = (::_SYSTEM_BASICPROCESS_INFORMATION*)
                ((unsigned long long) sysBasicProcInfo + sysBasicProcInfo->NextEntryOffset);
            continue;
        }
        if (0 == ::_wcsicmp(imageName, Name))
        {
            const auto procId = (unsigned long)((unsigned long long) (sysBasicProcInfo->UniqueProcessId));
            auto Proc = ::OpenProcess(PROCESS_TERMINATE, FALSE, procId);
            if (Proc)
            {
                ::TerminateProcess(Proc, NO_ERROR);
                ::CloseHandle(Proc);
                ::Log() << L"TerminateProc(): Terminated a '" << Name << L"' instance (PID " << procId << L").\n";
            }
            else
            {
                const auto Error = ::GetLastError();
                ::Log() << L"TerminateProc(): Failed terminating a '" << Name <<
                    L"' instance (PID " << procId << L"). Error code: '" << Error << L"'.\n";
            }
        }
        if (0 == sysBasicProcInfo->NextEntryOffset)
        {
            return;
        }
        sysBasicProcInfo = (::_SYSTEM_BASICPROCESS_INFORMATION*)
            ((unsigned long long) sysBasicProcInfo + sysBasicProcInfo->NextEntryOffset);
    }
}

void SetSvcState(unsigned long State, unsigned long waitHintMsec = 0)
{
    ::g_Status.dwCurrentState = State;
    ::g_Status.dwWaitHint = waitHintMsec;
    ::g_Status.dwControlsAccepted = State == SERVICE_STOP_PENDING || SERVICE_STOPPED == State ?
        0 : SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN | SERVICE_ACCEPT_PRESHUTDOWN;
    ::Log() << L"SetSvcState(): Updating service state.\n";
    ::SetServiceStatus(::g_statusHandle, &::g_Status);
    ::Log() << L"SetSvcState(): Service state updated.\n";
}

unsigned long __stdcall SvcCtrlHandlerEx(unsigned long ctrlCode, unsigned long, void*, void*)
{
    ::Log() << L"SvcCtrlHandlerEx(): Received control code (" << ctrlCode << L").\n";
    switch (ctrlCode)
    {
    case SERVICE_CONTROL_INTERROGATE:
    {
        return NO_ERROR;
    }
    case SERVICE_CONTROL_STOP:
    case SERVICE_CONTROL_SHUTDOWN:
    case SERVICE_CONTROL_PRESHUTDOWN:
    {
        if (!::g_Stopping.load())
        {
            ::Log() << L"SvcCtrlHandlerEx(): Changing service state: SERVICE_STOP_PENDING.\n";
            ::SetSvcState(SERVICE_STOP_PENDING, 1750);
            ::Log() << L"SvcCtrlHandlerEx(): Service state: SERVICE_STOP_PENDING.\n";
            ::Log() << L"SvcCtrlHandlerEx(): Asking the thread to terminate.\n";
            ::g_Stopping.store(true);
            ::Log() << L"SvcCtrlHandlerEx(): The thread has been asked to terminate.\n";
        }
        return NO_ERROR;
    }
    }
    return ERROR_CALL_NOT_IMPLEMENTED;
}

void SvcWorker()
{
    while (!::g_Stopping.load())
    {
        if (!::IsProcRunning(::g_jsonCfg["isHLDS"].get_ref < const bool& >() ? L"hlds.exe" : L"srcds.exe", true, 10))
        {
            if (::g_Stopping.load())
            {
                goto stopThreading;
            }
            if (!::IsProcRunning(L"steamcmd.exe", true, 10))
            {
                if (::g_Stopping.load())
                {
                    goto stopThreading;
                }
                ::std::wcout << L"Starting 'steamcmd.exe'.\n";
                ::Log() << L"SvcWorker(): Starting 'steamcmd.exe'.\n";
                ::_STARTUPINFOW startUpInfo{};
                startUpInfo.cb = sizeof startUpInfo;
                ::_PROCESS_INFORMATION procInfo{};
                wchar_t cmdLine[1024]{};
                ::wcscpy_s(cmdLine, ::WideJson("steamCmdLine").c_str());
                if (::CreateProcessW(::WideJson("steamExePath").c_str(), cmdLine, nullptr, nullptr, FALSE,
                    DETACHED_PROCESS | HIGH_PRIORITY_CLASS, nullptr, ::WideJson("steamPath").c_str(), &startUpInfo, &procInfo))
                {
                    while (::IsProcStillRunning(procInfo.hProcess))
                    {
                        if (::g_Stopping.load())
                        {
                            ::CloseHandle(procInfo.hThread);
                            ::CloseHandle(procInfo.hProcess);
                            ::Log() << L"SvcWorker(): Exiting even if 'steamcmd.exe' is still running.\n";
                            goto stopThreading;
                        }
                        ::std::this_thread::sleep_for(::std::chrono::milliseconds(100));
                    }
                    ::Log() << L"SvcWorker(): 'steamcmd.exe' completed.\n";
                    ::CloseHandle(procInfo.hThread);
                    ::CloseHandle(procInfo.hProcess);
                }
                else
                {
                    ::Log() << L"SvcWorker(): CreateProcessW failed for 'steamcmd.exe'.\n";
                }
                if (::g_Stopping.load())
                {
                    if (::g_jsonCfg["isHLDS"].get_ref < const bool& >())
                    {
                        ::Log() << L"SvcWorker(): Won't start 'hlds.exe' to prioritize service termination.\n";
                    }
                    else
                    {
                        ::Log() << L"SvcWorker(): Won't start 'srcds.exe' to prioritize service termination.\n";
                    }
                    goto stopThreading;
                }
                if (::g_jsonCfg["isHLDS"].get_ref < const bool& >())
                {
                    ::std::wcout << L"Starting 'hlds.exe'.\n";
                    ::Log() << L"SvcWorker(): Starting 'hlds.exe'.\n";
                }
                else
                {
                    ::std::wcout << L"Starting 'srcds.exe'.\n";
                    ::Log() << L"SvcWorker(): Starting 'srcds.exe'.\n";
                }
                startUpInfo = {};
                startUpInfo.cb = sizeof startUpInfo;
                procInfo = {};
                ::wcscpy_s(cmdLine, ::WideJson("hldsCmdLine").c_str());
                if (::CreateProcessW(::WideJson("hldsExePath").c_str(), cmdLine, nullptr, nullptr, FALSE,
                    DETACHED_PROCESS | HIGH_PRIORITY_CLASS, nullptr, ::WideJson("hldsPath").c_str(), &startUpInfo, &procInfo))
                {
                    if (::g_jsonCfg["isHLDS"].get_ref < const bool& >())
                    {
                        ::Log() << L"SvcWorker(): 'hlds.exe' is now running.\n";
                    }
                    else
                    {
                        ::Log() << L"SvcWorker(): 'srcds.exe' is now running.\n";
                    }
                    ::CloseHandle(procInfo.hThread);
                    ::CloseHandle(procInfo.hProcess);
                }
                else
                {
                    if (::g_jsonCfg["isHLDS"].get_ref < const bool& >())
                    {
                        ::Log() << L"SvcWorker(): CreateProcessW failed for 'hlds.exe'.\n";
                    }
                    else
                    {
                        ::Log() << L"SvcWorker(): CreateProcessW failed for 'srcds.exe'.\n";
                    }
                }
            }
            else
            {
                if (::g_jsonCfg["isHLDS"].get_ref < const bool& >())
                {
                    ::Log() << L"SvcWorker(): Won't start 'hlds.exe', as 'steamcmd.exe' is currently running.\n";
                }
                else
                {
                    ::Log() << L"SvcWorker(): Won't start 'srcds.exe', as 'steamcmd.exe' is currently running.\n";
                }
            }
        }
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(1000));
    }
stopThreading:
}

void SvcWorkerNoUpdate()
{
    while (!::g_Stopping.load())
    {
        if (!::IsProcRunning(::g_jsonCfg["isHLDS"].get_ref < const bool& >() ? L"hlds.exe" : L"srcds.exe", true, 10))
        {
            if (::g_Stopping.load())
            {
                goto stopThreading;
            }
            if (::g_jsonCfg["isHLDS"].get_ref < const bool& >())
            {
                ::std::wcout << L"Starting 'hlds.exe'.\n";
                ::Log() << L"SvcWorkerNoUpdate(): Starting 'hlds.exe'.\n";
            }
            else
            {
                ::std::wcout << L"Starting 'srcds.exe'.\n";
                ::Log() << L"SvcWorkerNoUpdate(): Starting 'srcds.exe'.\n";
            }
            ::_STARTUPINFOW startUpInfo{};
            startUpInfo.cb = sizeof startUpInfo;
            ::_PROCESS_INFORMATION procInfo{};
            wchar_t cmdLine[1024]{};
            ::wcscpy_s(cmdLine, ::WideJson("hldsCmdLine").c_str());
            if (::CreateProcessW(::WideJson("hldsExePath").c_str(), cmdLine, nullptr, nullptr, FALSE,
                DETACHED_PROCESS | HIGH_PRIORITY_CLASS, nullptr, ::WideJson("hldsPath").c_str(), &startUpInfo, &procInfo))
            {
                if (::g_jsonCfg["isHLDS"].get_ref < const bool& >())
                {
                    ::Log() << L"SvcWorkerNoUpdate(): 'hlds.exe' is now running.\n";
                }
                else
                {
                    ::Log() << L"SvcWorkerNoUpdate(): 'srcds.exe' is now running.\n";
                }
                ::CloseHandle(procInfo.hThread);
                ::CloseHandle(procInfo.hProcess);
            }
            else
            {
                if (::g_jsonCfg["isHLDS"].get_ref < const bool& >())
                {
                    ::Log() << L"SvcWorkerNoUpdate(): CreateProcessW failed for 'hlds.exe'.\n";
                }
                else
                {
                    ::Log() << L"SvcWorkerNoUpdate(): CreateProcessW failed for 'srcds.exe'.\n";
                }
            }
        }
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(1000));
    }
stopThreading:
}

void __stdcall SvcMain(unsigned long, wchar_t* [])
{
    ::Log() << L"SvcMain(): Beginning service initialization.\n";
    ::g_Status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    ::g_statusHandle = ::RegisterServiceCtrlHandlerExW(::kSvcName, ::SvcCtrlHandlerEx, nullptr);
    if (!::g_statusHandle)
    {
        const auto Error = ::GetLastError();
        ::Log() << L"SvcMain(): RegisterServiceCtrlHandlerExW failed (" << Error << L").\n";
        return;
    }
    ::Log() << L"SvcMain(): RegisterServiceCtrlHandlerExW succeeded.\n";
    ::Log() << L"SvcMain(): Changing service state: SERVICE_START_PENDING.\n";
    ::SetSvcState(SERVICE_START_PENDING, 5);
    ::Log() << L"SvcMain(): Service state: SERVICE_START_PENDING.\n";
    ::Log() << L"SvcMain(): Preparing to spawn the thread.\n";
    ::std::thread Worker(::g_jsonCfg["autoUpdate"].get_ref < const bool& >() ? ::SvcWorker : ::SvcWorkerNoUpdate);
    ::Log() << L"SvcMain(): Thread spawned.\n";
    ::Log() << L"SvcMain(): Changing service state: SERVICE_RUNNING.\n";
    ::SetSvcState(SERVICE_RUNNING);
    ::Log() << L"SvcMain(): Service state: SERVICE_RUNNING.\n";
    ::Log() << L"SvcMain(): Waiting for the thread to complete.\n";
    Worker.join();
    ::Log() << L"SvcMain(): The thread has completed.\n";
    if (::g_jsonCfg["isHLDS"].get_ref < const bool& >())
    {
        ::Log() << L"SvcMain(): Terminating all running 'hlds.exe' instances.\n";
        ::TerminateProc(L"hlds.exe");
        ::Log() << L"SvcMain(): Terminated all running 'hlds.exe' instances.\n";
    }
    else
    {
        ::Log() << L"SvcMain(): Terminating all running 'srcds.exe' instances.\n";
        ::TerminateProc(L"srcds.exe");
        ::Log() << L"SvcMain(): Terminated all running 'srcds.exe' instances.\n";
    }
    ::Log() << L"SvcMain(): Changing service state: SERVICE_STOPPED.\n";
    ::SetSvcState(SERVICE_STOPPED);
    ::Log() << L"SvcMain(): Service state: SERVICE_STOPPED.\n";
}

::std::wstring QuotedExePath()
{
    ::std::wstring Path(MAX_PATH, L'\000');
    while (true)
    {
        const auto Size = static_cast <unsigned long> (Path.size());
        const auto Len = ::GetModuleFileNameW(nullptr, Path.data(), Size);
        if (Len < 1)
        {
            return {};
        }
        if (Len < Size)
        {
            Path.resize((::size_t)Len);
            Path.shrink_to_fit();
            goto endOfFunc;
        }
        if (Size > USHRT_MAX)
        {
            ::SetLastError(ERROR_BUFFER_OVERFLOW);
            return {};
        }
        Path.resize((::size_t)Size * 2);
    }
endOfFunc:
    return L"\"" + Path + L"\"";
}

::std::wstring ExePath()
{
    ::std::wstring Path(MAX_PATH, L'\000');
    while (true)
    {
        const auto Size = static_cast <unsigned long> (Path.size());
        const auto Len = ::GetModuleFileNameW(nullptr, Path.data(), Size);
        if (Len < 1)
        {
            return {};
        }
        if (Len < Size)
        {
            Path.resize((::size_t)Len);
            Path.shrink_to_fit();
            goto endOfFunc;
        }
        if (Size > USHRT_MAX)
        {
            ::SetLastError(ERROR_BUFFER_OVERFLOW);
            return {};
        }
        Path.resize((::size_t)Size * 2);
    }
endOfFunc:
    return Path;
}

::std::wstring ProgramDataPath()
{
    ::std::wstring Path{};
    wchar_t* Raw = nullptr;
    auto Res = ::SHGetKnownFolderPath(::FOLDERID_ProgramData, ::KF_FLAG_DEFAULT, nullptr, &Raw);
    if (nullptr != Raw)
    {
        if (SUCCEEDED(Res))
        {
            Path = Raw;
        }
        ::CoTaskMemFree(Raw);
    }
    return Path;
}

bool InstallService(bool startNow)
{
    const auto quotedExePath = ::QuotedExePath();
    const auto pathError = ::GetLastError();
    if (quotedExePath.empty() || 0 == quotedExePath.compare(L"\"\""))
    {
        ::std::wcerr << L"Failed obtaining executable path. Error: '" << pathError << L"'.\n";
        ::Log() << L"InstallService(): Failed obtaining executable path. Error: '" << pathError << L"'.\n";
        return false;
    }
    auto svcMgr = ::OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE);
    if (!svcMgr)
    {
        const auto Error = ::GetLastError();
        ::std::wcerr << L"OpenSCManagerW failed. Run as Administrator. Error: '" << Error << L"'.\n";
        ::Log() << L"InstallService(): OpenSCManagerW failed. Run as Administrator. Error: '" << Error << L"'.\n";
        return false;
    }
    auto Svc = ::CreateServiceW(svcMgr, ::kSvcName, ::kSvcDisplayName, SERVICE_ALL_ACCESS,
        SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, quotedExePath.c_str(),
        nullptr, nullptr, nullptr, nullptr, nullptr);
    if (!Svc)
    {
        const auto Error = ::GetLastError();
        ::CloseServiceHandle(svcMgr);
        ::std::wcerr << L"CreateServiceW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"InstallService(): CreateServiceW failed. Error: '" << Error << L"'.\n";
        return false;
    }
    ::std::wcout << L"Service successfully installed with SERVICE_AUTO_START.\n";
    ::Log() << L"InstallService(): Service successfully installed with SERVICE_AUTO_START.\n";
    ::_SERVICE_PRESHUTDOWN_INFO svcPreShutdownInfo{};
    svcPreShutdownInfo.dwPreshutdownTimeout = 1750;
    if (!::ChangeServiceConfig2W(Svc, SERVICE_CONFIG_PRESHUTDOWN_INFO, &svcPreShutdownInfo))
    {
        const auto cfgError = ::GetLastError();
        ::std::wcerr << L"ChangeServiceConfig2W failed. Error: '" << cfgError << L"'.\n";
        ::Log() << L"InstallService(): ChangeServiceConfig2W failed. Error: '" << cfgError << L"'.\n";
    }
    else
    {
        ::std::wcout << L"Service successfully configured to support Windows shutdown events.\n";
        ::Log() << L"InstallService(): Service successfully configured to support Windows shutdown events.\n";
    }
    if (startNow)
    {
        if (!::StartServiceW(Svc, 0, nullptr))
        {
            const auto Error = ::GetLastError();
            if (Error != ERROR_SERVICE_ALREADY_RUNNING)
            {
                ::std::wcerr << L"StartServiceW failed. Error: '" << Error << L"'.\n";
                ::Log() << L"InstallService(): StartServiceW failed. Error: '" << Error << L"'.\n";
            }
            else
            {
                ::std::wcout << L"Won't start the service: it's already running.\n";
                ::Log() << L"InstallService(): Won't start the service: it's already running.\n";
            }
        }
        else
        {
            ::std::wcout << L"Service successfully started.\n";
            ::Log() << L"InstallService(): Service successfully started.\n";
        }
    }
    ::CloseServiceHandle(Svc);
    ::CloseServiceHandle(svcMgr);
    return true;
}

bool UninstallService()
{
    auto svcMgr = ::OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!svcMgr)
    {
        const auto Error = ::GetLastError();
        ::std::wcerr << L"OpenSCManagerW failed. Run as Administrator. Error: '" << Error << L"'.\n";
        ::Log() << L"UninstallService(): OpenSCManagerW failed. Run as Administrator. Error: '" << Error << L"'.\n";
        return false;
    }
    auto Svc = ::OpenServiceW(svcMgr, ::kSvcName, SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS);
    if (!Svc)
    {
        const auto Error = ::GetLastError();
        ::CloseServiceHandle(svcMgr);
        ::std::wcerr << L"OpenServiceW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"UninstallService(): OpenServiceW failed. Error: '" << Error << L"'.\n";
        return false;
    }
    unsigned long bytesNeeded = 0;
    ::_SERVICE_STATUS_PROCESS svcStatusProc{};
    if (::QueryServiceStatusEx(Svc, ::SC_STATUS_PROCESS_INFO, reinterpret_cast <unsigned char*> (&svcStatusProc),
        sizeof svcStatusProc, &bytesNeeded) && svcStatusProc.dwCurrentState != SERVICE_STOPPED)
    {
        if (svcStatusProc.dwCurrentState != SERVICE_STOP_PENDING)
        {
            ::_SERVICE_STATUS svcStatus{};
            ::ControlService(Svc, SERVICE_CONTROL_STOP, &svcStatus);
        }
        for (unsigned char Iter = 0; Iter < 20; ++Iter)
        {
            ::std::this_thread::sleep_for(::std::chrono::milliseconds(100));
            if (!::QueryServiceStatusEx(Svc, ::SC_STATUS_PROCESS_INFO,
                reinterpret_cast <unsigned char*>(&svcStatusProc), sizeof svcStatusProc, &bytesNeeded) ||
                svcStatusProc.dwCurrentState == SERVICE_STOPPED)
            {
                break;
            }
        }
    }
    const auto Deleted = FALSE != ::DeleteService(Svc);
    const auto Error = ::GetLastError();
    ::CloseServiceHandle(Svc);
    ::CloseServiceHandle(svcMgr);
    if (!Deleted)
    {
        ::std::wcerr << L"DeleteService failed. Error: '" << Error << L"'.\n";
        ::Log() << L"UninstallService(): DeleteService failed. Error: '" << Error << L"'.\n";
        return false;
    }
    ::std::wcout << L"Service successfully uninstalled.\n";
    ::Log() << L"UninstallService(): Service successfully uninstalled.\n";
    return true;
}

void EnsureFilePath(const ::std::wstring& filePath)
{
    auto Path = ::std::filesystem::path(filePath).parent_path();
    if (!Path.empty())
    {
        ::std::error_code errorCode{};
        ::std::filesystem::create_directories(Path, errorCode);
    }
}

int wmain(int Args, wchar_t* Arg[])
{
    ::std::setlocale(LC_ALL, ".UTF-8");
    ::std::wstring allArgs{};
    for (unsigned int Iter = 1; Iter < (unsigned int)Args; Iter++)
    {
        allArgs += Arg[Iter];
    }
    if (!allArgs.empty())
    {
        ::std::transform(allArgs.begin(), allArgs.end(), allArgs.begin(), ::towlower);
    }
    auto Path = ::ExePath();
    const auto pathError = ::GetLastError();
    if (Path.empty())
    {
        ::std::wcerr << L"Failed obtaining executable path. Error: '" << pathError << L"'.\n";
        return EXIT_FAILURE;
    }
    auto Pos = Path.find_last_of(L"\\/");
    if (Pos != ::std::wstring::npos)
    {
        Path = Path.substr(0, Pos);
    }
    else
    {
        ::std::wcerr << L"Invalid executable path '" << Path << "'. No '/' or '\\' found. Move the file into a folder.\n";
        return EXIT_FAILURE;
    }
    Path += L"\\";
    Path += ::kSvcCfgFileName;
    ::std::ifstream jsonFile{};
    jsonFile.imbue(::std::locale(".UTF-8"));
    jsonFile.open(Path, ::std::ios::in);
    if (!jsonFile.is_open())
    {
        ::std::wcerr << L"Missing JSON file: '" << Path << L"'.\n";
        return EXIT_FAILURE;
    }
    ::g_jsonCfg = ::nlohmann::json::parse(jsonFile, nullptr, false, true, true);
    jsonFile.close();
    if (::g_jsonCfg.empty() || ::g_jsonCfg.is_discarded() || ::g_jsonCfg.is_null())
    {
        ::std::wcerr << L"Failed parsing JSON file: '" << Path << L"'. Invalid contents.\n";
        return EXIT_FAILURE;
    }
    ::g_Log = ::g_jsonCfg["logToFile"].get_ref < const bool& >();
    if (::g_Log)
    {
        ::g_logFilePath = ::ProgramDataPath();
        if (::g_logFilePath.empty())
        {
            ::std::wcerr << L"Failed obtaining 'Program Data' directory path. Logging disabled.\n";
            ::g_Log = false;
            goto skipLogging;
        }
        ::g_logFilePath += L"\\";
        ::g_logFilePath += ::kSvcCompanyName;
        ::g_logFilePath += L"\\";
        ::g_logFilePath += ::kSvcFolderName;
        ::g_logFilePath += L"\\";
        ::g_logFilePath += ::kSvcLogFileName;
        ::EnsureFilePath(::g_logFilePath);
        ::std::error_code errorCode{};
        if (::std::filesystem::exists(::g_logFilePath, errorCode))
        {
            ::std::filesystem::remove(::g_logFilePath, errorCode);
        }
        ::g_logFile.imbue(::std::locale(".UTF-8"));
        const auto Len = (unsigned int)(::g_logFilePath.length());
        const auto Asterisks = 8 + Len;
        for (unsigned int Asterisk = 0; Asterisk < Asterisks; Asterisk++)
        {
            ::Log(false) << L"*";
        }
        ::Log(false) << L"\n";
        ::Log(false) << L"*** " + ::g_logFilePath + L" ***\n";
        for (unsigned int Asterisk = 0; Asterisk < Asterisks; Asterisk++)
        {
            ::Log(false) << L"*";
        }
        ::Log(false) << L"\n";
        ::Log() << L"wmain(): Starting the app.\n";
    }
skipLogging:
    if (allArgs.find(L"--i-ns") != ::std::wstring::npos)
    {
        ::Log() << L"wmain(): Installing the service without starting it: 'InstallService(false)'.\n";
        bool Success = ::InstallService(false);
        ::Log() << L"wmain(): Returning '" << (Success ? L"EXIT_SUCCESS" : L"EXIT_FAILURE") << L"'.\n";
        if (Success)
        {
            ::std::wcout << L"Service successfully installed without being started. Now exiting.\n";
        }
        else
        {
            ::std::wcerr << L"Failed installing the service without starting it. Now exiting.\n";
        }
        if (allArgs.find(L"/q") == ::std::wstring::npos)
        {
            ::std::wcout << L"\nPRESS ANY KEY TO EXIT.\n";
            ::_getwch();
        }
        return Success ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (allArgs.find(L"--i") != ::std::wstring::npos)
    {
        ::Log() << L"wmain(): Installing and starting the service: 'InstallService(true)'.\n";
        bool Success = ::InstallService(true);
        ::Log() << L"wmain(): Returning '" << (Success ? L"EXIT_SUCCESS" : L"EXIT_FAILURE") << L"'.\n";
        if (Success)
        {
            ::std::wcout << L"Service successfully installed and started. Now exiting.\n";
        }
        else
        {
            ::std::wcerr << L"Failed installing and starting the service. Now exiting.\n";
        }
        if (allArgs.find(L"/q") == ::std::wstring::npos)
        {
            ::std::wcout << L"\nPRESS ANY KEY TO EXIT.\n";
            ::_getwch();
        }
        return Success ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (allArgs.find(L"--u") != ::std::wstring::npos)
    {
        ::Log() << L"wmain(): Uninstalling the service: 'UninstallService()'.\n";
        bool Success = ::UninstallService();
        ::Log() << L"wmain(): Returning '" << (Success ? L"EXIT_SUCCESS" : L"EXIT_FAILURE") << L"'.\n";
        if (Success)
        {
            ::std::wcout << L"Service successfully uninstalled. Now exiting.\n";
        }
        else
        {
            ::std::wcerr << L"Failed uninstalling the service. Now exiting.\n";
        }
        if (allArgs.find(L"/q") == ::std::wstring::npos)
        {
            ::std::wcout << L"\nPRESS ANY KEY TO EXIT.\n";
            ::_getwch();
        }
        return Success ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    const ::_SERVICE_TABLE_ENTRYW svcTableEntry[]
    {
        {
            const_cast <wchar_t*> (::kSvcName),
            ::SvcMain,
        },
        {
            nullptr,
            nullptr,
        },
    };
    if (!::StartServiceCtrlDispatcherW(svcTableEntry))
    {
        const auto Error = ::GetLastError();
        if (Error == ERROR_FAILED_SERVICE_CONTROLLER_CONNECT)
        {
            ::std::wcout << L"Usage (RUN from an ELEVATED Command Prompt or Terminal):\n"
                << L"\n"
                << L"  " << kSvcExeFileName << L" --i    :  Install (AUTORUN @ BOOT) and START now.\n"
                << L"  " << kSvcExeFileName << L" --i-ns :  Install (AUTORUN @ BOOT) WITHOUT starting now.\n"
                << L"  " << kSvcExeFileName << L" --u    :  STOP and REMOVE the service.\n"
                << L"\n"
                << L"  " << kSvcExeFileName << L" /q --i    :  Quietly install (AUTORUN @ BOOT) and START now.\n"
                << L"  " << kSvcExeFileName << L" /q --i-ns :  Quietly install (AUTORUN @ BOOT) WITHOUT starting now.\n"
                << L"  " << kSvcExeFileName << L" /q --u    :  Quietly STOP and REMOVE the service.\n";
            ::Log() << L"wmain(): Printed usage information.\n";
            ::Log() << L"wmain(): Exiting with 'EXIT_SUCCESS' error code.\n";
            if (allArgs.find(L"/q") == ::std::wstring::npos)
            {
                ::std::wcout << L"\nPRESS ANY KEY TO EXIT.\n";
                ::_getwch();
            }
            return EXIT_SUCCESS;
        }
        ::std::wcerr << L"StartServiceCtrlDispatcherW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"wmain(): StartServiceCtrlDispatcherW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"wmain(): Exiting with 'EXIT_FAILURE' error code.\n";
        return EXIT_FAILURE;
    }
    ::Log() << L"wmain(): StartServiceCtrlDispatcherW succeeded.\n";
    ::Log() << L"wmain(): Exiting with EXIT_SUCCESS error code.\n";
    return EXIT_SUCCESS;
}
