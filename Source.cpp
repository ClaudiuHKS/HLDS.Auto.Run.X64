
#ifndef _WIN64
#error Only x64 is supported.
#endif

#include "nlohmann/json.hpp"

#include <mutex>
#include <fstream>
#include <iostream>

#include <Windows.h>
#include <TlHelp32.h>
#include <ShlObj.h>
#include <UserEnv.h>

#include <winternl.h>

constexpr wchar_t kSvcName[] = L"HLDS.Auto.Run.X64";
constexpr wchar_t kSvcDisplayName[] = L"HLDS.Auto.Run.X64";
constexpr wchar_t kSvcFolder[] = L"HLDS.Auto.Run.X64";
constexpr wchar_t kSvcCfg[] = L"HLDS.Auto.Run.X64.INI";
constexpr wchar_t kSvcExe[] = L"HLDS.Auto.Run.X64.EXE";
constexpr wchar_t kSvcCompany[] = L"Hattrick Industries®";

::_SERVICE_STATUS g_Status{};
::SERVICE_STATUS_HANDLE__* g_statusHandle = nullptr;
::std::atomic < bool > g_Stopping{};
::std::wstring g_svcName{};
::std::wstring g_svcDispName{};
::std::wstring g_logFilePath{};
::std::wstring g_exePath{};
::std::wstring g_cfgPath{};
::std::wstring g_Params{};
::std::wstring g_svCmdLine{};
::std::wofstream g_logFile{};
::std::mutex g_logMutex{};
::std::mutex g_mainMutex{};
::nlohmann::json g_Config{};
bool g_Log = false;
bool g_HLDS = false;
bool g_Update = false;
bool g_asUser = false;
bool g_inhHandles = false;
bool g_inhEnviron = false;
bool g_inhThread = false;
bool g_inhProcess = false;
unsigned int g_svPort = 0;
unsigned long g_svFlags = 0;
unsigned long g_steamFlags = 0;
unsigned long g_svcInsFlags = 0;
unsigned long g_svcRunFlags = 0;
unsigned long g_mainPrio = 0;
void* g_curProc = nullptr;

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
        const ::std::lock_guard < ::std::mutex > Lock(::g_logMutex);
        ::g_logFile.open(::g_logFilePath, m_openMode);
        if (::g_logFile.is_open())
        {
            if (m_Time)
            {
                static char Buffer[32]{};
                static ::_SYSTEMTIME sysTime{};
                ::GetLocalTime(&sysTime);
                ::_snprintf_s(Buffer, sizeof Buffer, _TRUNCATE, "[%04u-%02u-%02u @ %02u:%02u:%02u.%03u] ",
                    sysTime.wYear, sysTime.wMonth, sysTime.wDay, sysTime.wHour, sysTime.wMinute,
                    sysTime.wSecond, sysTime.wMilliseconds);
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
    ::std::wostringstream m_Buffer{};
    ::std::wofstream::openmode m_openMode = ::std::wofstream::out | ::std::wofstream::app;
    bool m_Time = true;
};

void SetupProcess(void*& Proc, bool alterExecutionSpeed, bool slowExecutionSpeed,
    bool alterPriorityBoost, bool slowPriorityBoost, bool alterPriorityClass,
    unsigned long priorityClass, bool alterMemPriority, unsigned long memPriority)
{
    if (alterPriorityClass)
    {
        ::SetPriorityClass(Proc, priorityClass);
    }
    if (alterPriorityBoost)
    {
        ::SetProcessPriorityBoost(Proc, slowPriorityBoost ? TRUE : FALSE);
    }
    if (alterExecutionSpeed)
    {
        ::_PROCESS_POWER_THROTTLING_STATE Info{};
        Info.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
        Info.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED |
            PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
        if (slowExecutionSpeed)
        {
            Info.StateMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED |
                PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
        }
        else
        {
            Info.StateMask = 0;
        }
        ::SetProcessInformation(Proc, ::ProcessPowerThrottling, &Info, sizeof Info);
    }
    if (alterMemPriority)
    {
        ::_MEMORY_PRIORITY_INFORMATION Info{};
        Info.MemoryPriority = memPriority;
        ::SetProcessInformation(Proc, ::ProcessMemoryPriority, &Info, sizeof Info);
    }
}

void SetupSteam(void*& Proc)
{
    bool slowPriorityBoost = false;
    bool slowExecutionSpeed = false;
    unsigned long priorityClass = NORMAL_PRIORITY_CLASS;
    unsigned long memPriority = MEMORY_PRIORITY_NORMAL;
    if (::g_steamFlags & REALTIME_PRIORITY_CLASS)
    {
        priorityClass = REALTIME_PRIORITY_CLASS;
    }
    else if (::g_steamFlags & HIGH_PRIORITY_CLASS)
    {
        priorityClass = HIGH_PRIORITY_CLASS;
    }
    else if (::g_steamFlags & ABOVE_NORMAL_PRIORITY_CLASS)
    {
        priorityClass = ABOVE_NORMAL_PRIORITY_CLASS;
    }
    else if (::g_steamFlags & BELOW_NORMAL_PRIORITY_CLASS)
    {
        priorityClass = BELOW_NORMAL_PRIORITY_CLASS;
        memPriority = MEMORY_PRIORITY_MEDIUM;
    }
    else if (::g_steamFlags & IDLE_PRIORITY_CLASS)
    {
        priorityClass = IDLE_PRIORITY_CLASS;
        memPriority = MEMORY_PRIORITY_VERY_LOW;
        slowPriorityBoost = true;
        slowExecutionSpeed = true;
    }
    ::SetupProcess(Proc, true, slowExecutionSpeed, true, slowPriorityBoost,
        true, priorityClass, true, memPriority);
}

void SetupServer(void*& Proc)
{
    bool slowPriorityBoost = false;
    bool slowExecutionSpeed = false;
    unsigned long priorityClass = NORMAL_PRIORITY_CLASS;
    unsigned long memPriority = MEMORY_PRIORITY_NORMAL;
    if (::g_svFlags & REALTIME_PRIORITY_CLASS)
    {
        priorityClass = REALTIME_PRIORITY_CLASS;
    }
    else if (::g_svFlags & HIGH_PRIORITY_CLASS)
    {
        priorityClass = HIGH_PRIORITY_CLASS;
    }
    else if (::g_svFlags & ABOVE_NORMAL_PRIORITY_CLASS)
    {
        priorityClass = ABOVE_NORMAL_PRIORITY_CLASS;
    }
    else if (::g_svFlags & BELOW_NORMAL_PRIORITY_CLASS)
    {
        priorityClass = BELOW_NORMAL_PRIORITY_CLASS;
        memPriority = MEMORY_PRIORITY_MEDIUM;
    }
    else if (::g_svFlags & IDLE_PRIORITY_CLASS)
    {
        priorityClass = IDLE_PRIORITY_CLASS;
        memPriority = MEMORY_PRIORITY_VERY_LOW;
        slowPriorityBoost = true;
        slowExecutionSpeed = true;
    }
    ::SetupProcess(Proc, true, slowExecutionSpeed, true, slowPriorityBoost,
        true, priorityClass, true, memPriority);
}

void SetupSelf(void*& Proc)
{
    bool slowPriorityBoost = false;
    bool slowExecutionSpeed = false;
    unsigned long priorityClass = NORMAL_PRIORITY_CLASS;
    unsigned long memPriority = MEMORY_PRIORITY_NORMAL;
    if (::g_mainPrio & REALTIME_PRIORITY_CLASS)
    {
        priorityClass = REALTIME_PRIORITY_CLASS;
    }
    else if (::g_mainPrio & HIGH_PRIORITY_CLASS)
    {
        priorityClass = HIGH_PRIORITY_CLASS;
    }
    else if (::g_mainPrio & ABOVE_NORMAL_PRIORITY_CLASS)
    {
        priorityClass = ABOVE_NORMAL_PRIORITY_CLASS;
    }
    else if (::g_mainPrio & BELOW_NORMAL_PRIORITY_CLASS)
    {
        priorityClass = BELOW_NORMAL_PRIORITY_CLASS;
        memPriority = MEMORY_PRIORITY_MEDIUM;
    }
    else if (::g_mainPrio & IDLE_PRIORITY_CLASS)
    {
        priorityClass = IDLE_PRIORITY_CLASS;
        memPriority = MEMORY_PRIORITY_VERY_LOW;
        slowPriorityBoost = true;
        slowExecutionSpeed = true;
    }
    ::SetupProcess(Proc, true, slowExecutionSpeed, true, slowPriorityBoost,
        true, priorityClass, true, memPriority);
}

auto FindPort(const ::std::wstring& Buffer, unsigned int& Port)
{
    const auto Len = Buffer.length();
    auto Pos = Buffer.find(L" -port ");
    if (Pos == ::std::string::npos)
    {
        Pos = Buffer.find(L" +port ");
        if (Pos == ::std::string::npos)
        {
            return false;
        }
    }
    Pos += 7;
    while (!::isdigit(Buffer[Pos]))
    {
        if (++Pos >= Len)
        {
            return false;
        }
    }
    Port = ::_wtoi(Buffer.data() + Pos);
    return true;
}

::std::wstring ReadProcessArgs(unsigned long procId, unsigned long sleepMsec = 0)
{
    void* Proc = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, procId);
    if (!Proc)
    {
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    ::_PROCESS_BASIC_INFORMATION Info{};
    if (!NT_SUCCESS(::NtQueryInformationProcess(Proc, ::ProcessBasicInformation,
        &Info, sizeof Info, nullptr)) || !Info.PebBaseAddress)
    {
        ::CloseHandle(Proc);
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    ::size_t argsBase = 0;
    if (!::ReadProcessMemory(Proc, reinterpret_cast <const unsigned char*> (Info.PebBaseAddress) + 32,
        &argsBase, sizeof argsBase, nullptr) || !argsBase)
    {
        ::CloseHandle(Proc);
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    const auto argsAddr = reinterpret_cast <const unsigned char*> (argsBase);
    unsigned short Size = 0;
    if (!::ReadProcessMemory(Proc, argsAddr + 112, &Size, sizeof Size, nullptr) || !Size)
    {
        ::CloseHandle(Proc);
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    ::size_t bufBase = 0;
    if (!::ReadProcessMemory(Proc, argsAddr + 120, &bufBase, sizeof bufBase, nullptr) || !bufBase)
    {
        ::CloseHandle(Proc);
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    ::std::wstring Res(Size / sizeof(wchar_t), L'\000');
    if (!::ReadProcessMemory(Proc, reinterpret_cast <const void*> (bufBase), Res.data(), Size, nullptr))
    {
        ::CloseHandle(Proc);
        return {};
    }
    ::CloseHandle(Proc);
    return Res;
}

::std::wstring ReadProcessArgs(void*& Proc, unsigned long sleepMsec = 0)
{
    ::_PROCESS_BASIC_INFORMATION Info{};
    if (!NT_SUCCESS(::NtQueryInformationProcess(Proc, ::ProcessBasicInformation,
        &Info, sizeof Info, nullptr)) || !Info.PebBaseAddress)
    {
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    ::size_t argsBase = 0;
    if (!::ReadProcessMemory(Proc, reinterpret_cast <const unsigned char*> (Info.PebBaseAddress) + 32,
        &argsBase, sizeof argsBase, nullptr) || !argsBase)
    {
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    const auto argsAddr = reinterpret_cast <const unsigned char*> (argsBase);
    unsigned short Size = 0;
    if (!::ReadProcessMemory(Proc, argsAddr + 112, &Size, sizeof Size, nullptr) || !Size)
    {
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    ::size_t bufBase = 0;
    if (!::ReadProcessMemory(Proc, argsAddr + 120, &bufBase, sizeof bufBase, nullptr) || !bufBase)
    {
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    ::std::wstring Res(Size / sizeof(wchar_t), L'\000');
    if (!::ReadProcessMemory(Proc, reinterpret_cast <const void*> (bufBase), Res.data(), Size, nullptr))
    {
        return {};
    }
    return Res;
}

BOOL DuplicateProcessToken(void*& Res)
{
    Res = nullptr;
    void* Token = nullptr;
    if (FALSE == ::OpenProcessToken(::g_curProc, TOKEN_ALL_ACCESS, &Token))
    {
        if (Token)
        {
            ::CloseHandle(Token);
        }
        return FALSE;
    }
    if (FALSE == ::DuplicateTokenEx(Token, MAXIMUM_ALLOWED, nullptr, ::SecurityAnonymous, ::TokenPrimary, &Res))
    {
        if (Res)
        {
            ::CloseHandle(Res);
            Res = nullptr;
        }
        ::CloseHandle(Token);
        return FALSE;
    }
    ::CloseHandle(Token);
    return TRUE;
}

auto SetupSecurityAttributes(::_SECURITY_ATTRIBUTES& secAttrib, void* secDescriptor, bool inheritHandle)
{
    secAttrib.nLength = sizeof ::_SECURITY_ATTRIBUTES;
    secAttrib.lpSecurityDescriptor = secDescriptor;
    secAttrib.bInheritHandle = inheritHandle ? TRUE : FALSE;
}

auto PrepServiceFlags(const ::std::string& Buffer)
{
    unsigned long Flags = 0;
    if (Buffer.contains("SERVICE_ADAPTER"))
    {
        Flags |= SERVICE_ADAPTER;
    }
    if (Buffer.contains("SERVICE_FILE_SYSTEM_DRIVER"))
    {
        Flags |= SERVICE_FILE_SYSTEM_DRIVER;
    }
    if (Buffer.contains("SERVICE_KERNEL_DRIVER"))
    {
        Flags |= SERVICE_KERNEL_DRIVER;
    }
    if (Buffer.contains("SERVICE_RECOGNIZER_DRIVER"))
    {
        Flags |= SERVICE_RECOGNIZER_DRIVER;
    }
    if (Buffer.contains("SERVICE_WIN32_OWN_PROCESS"))
    {
        Flags |= SERVICE_WIN32_OWN_PROCESS;
    }
    if (Buffer.contains("SERVICE_WIN32_SHARE_PROCESS"))
    {
        Flags |= SERVICE_WIN32_SHARE_PROCESS;
    }
    if (Buffer.contains("SERVICE_INTERACTIVE_PROCESS"))
    {
        Flags |= SERVICE_INTERACTIVE_PROCESS;
    }
    return Flags;
}

auto PrepPriorityFlags(const ::std::string& Buffer)
{
    unsigned long Flags = 0;
    if (Buffer.contains("NORMAL_PRIORITY_CLASS"))
    {
        Flags |= NORMAL_PRIORITY_CLASS;
    }
    if (Buffer.contains("BELOW_NORMAL_PRIORITY_CLASS"))
    {
        Flags |= BELOW_NORMAL_PRIORITY_CLASS;
    }
    if (Buffer.contains("IDLE_PRIORITY_CLASS") || Buffer.contains("LOW_PRIORITY_CLASS"))
    {
        Flags |= IDLE_PRIORITY_CLASS;
    }
    if (Buffer.contains("ABOVE_NORMAL_PRIORITY_CLASS"))
    {
        Flags |= ABOVE_NORMAL_PRIORITY_CLASS;
    }
    if (Buffer.contains("REALTIME_PRIORITY_CLASS"))
    {
        Flags |= REALTIME_PRIORITY_CLASS;
    }
    if (Buffer.contains("HIGH_PRIORITY_CLASS"))
    {
        Flags |= HIGH_PRIORITY_CLASS;
    }
    return Flags;
}

auto PrepCreationFlags(const ::std::string& Buffer)
{
    unsigned long Flags = 0;
    if (Buffer.contains("CREATE_BREAKAWAY_FROM_JOB"))
    {
        Flags |= CREATE_BREAKAWAY_FROM_JOB;
    }
    if (Buffer.contains("CREATE_DEFAULT_ERROR_MODE"))
    {
        Flags |= CREATE_DEFAULT_ERROR_MODE;
    }
    if (Buffer.contains("CREATE_NEW_CONSOLE"))
    {
        Flags |= CREATE_NEW_CONSOLE;
    }
    if (Buffer.contains("CREATE_NEW_PROCESS_GROUP"))
    {
        Flags |= CREATE_NEW_PROCESS_GROUP;
    }
    if (Buffer.contains("CREATE_NO_WINDOW"))
    {
        Flags |= CREATE_NO_WINDOW;
    }
    if (Buffer.contains("CREATE_PROTECTED_PROCESS"))
    {
        Flags |= CREATE_PROTECTED_PROCESS;
    }
    if (Buffer.contains("CREATE_PRESERVE_CODE_AUTHZ_LEVEL"))
    {
        Flags |= CREATE_PRESERVE_CODE_AUTHZ_LEVEL;
    }
    if (Buffer.contains("CREATE_SECURE_PROCESS"))
    {
        Flags |= CREATE_SECURE_PROCESS;
    }
    if (Buffer.contains("CREATE_SEPARATE_WOW_VDM"))
    {
        Flags |= CREATE_SEPARATE_WOW_VDM;
    }
    if (Buffer.contains("CREATE_SHARED_WOW_VDM"))
    {
        Flags |= CREATE_SHARED_WOW_VDM;
    }
    if (Buffer.contains("CREATE_SUSPENDED"))
    {
        Flags |= CREATE_SUSPENDED;
    }
    if (Buffer.contains("CREATE_UNICODE_ENVIRONMENT"))
    {
        Flags |= CREATE_UNICODE_ENVIRONMENT;
    }
    if (Buffer.contains("DEBUG_ONLY_THIS_PROCESS"))
    {
        Flags |= DEBUG_ONLY_THIS_PROCESS;
    }
    if (Buffer.contains("DEBUG_PROCESS"))
    {
        Flags |= DEBUG_PROCESS;
    }
    if (Buffer.contains("DETACHED_PROCESS"))
    {
        Flags |= DETACHED_PROCESS;
    }
    if (Buffer.contains("EXTENDED_STARTUPINFO_PRESENT"))
    {
        Flags |= EXTENDED_STARTUPINFO_PRESENT;
    }
    if (Buffer.contains("INHERIT_PARENT_AFFINITY"))
    {
        Flags |= INHERIT_PARENT_AFFINITY;
    }
    if (Buffer.contains("NORMAL_PRIORITY_CLASS"))
    {
        Flags |= NORMAL_PRIORITY_CLASS;
    }
    if (Buffer.contains("BELOW_NORMAL_PRIORITY_CLASS"))
    {
        Flags |= BELOW_NORMAL_PRIORITY_CLASS;
    }
    if (Buffer.contains("IDLE_PRIORITY_CLASS") || Buffer.contains("LOW_PRIORITY_CLASS"))
    {
        Flags |= IDLE_PRIORITY_CLASS;
    }
    if (Buffer.contains("ABOVE_NORMAL_PRIORITY_CLASS"))
    {
        Flags |= ABOVE_NORMAL_PRIORITY_CLASS;
    }
    if (Buffer.contains("REALTIME_PRIORITY_CLASS"))
    {
        Flags |= REALTIME_PRIORITY_CLASS;
    }
    if (Buffer.contains("HIGH_PRIORITY_CLASS"))
    {
        Flags |= HIGH_PRIORITY_CLASS;
    }
    return Flags;
}

::std::wstring WidenString(const std::string& Buffer)
{
    if (Buffer.empty())
    {
        return {};
    }
    const auto Size = static_cast <int> (Buffer.size());
    const auto Needed = ::MultiByteToWideChar(CP_UTF8, 0, Buffer.data(), Size, nullptr, 0);
    if (Needed < 1)
    {
        return {};
    }
    ::std::wstring Wide(static_cast <::size_t>(Needed), L'\000');
    const auto Converted = ::MultiByteToWideChar(CP_UTF8, 0, Buffer.data(), Size, Wide.data(), Needed);
    if (Converted < 1)
    {
        return {};
    }
    return Wide;
}

auto WidenJson(const char* Key)
{
    return ::WidenString(::g_Config[Key].get_ref < const ::std::string& >());
}

auto IsProcRunning(const wchar_t* Name, bool usePort = false, unsigned int Port = 0,
    bool canSkip = false, unsigned long sleepMsec = 0)
{
    const auto Procs = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (INVALID_HANDLE_VALUE == Procs)
    {
        ::Log() << L"IsProcRunning(): CreateToolhelp32Snapshot failed.\n";
        return false;
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    static ::tagPROCESSENTRY32W Entry{};
    Entry.dwSize = sizeof Entry;
    if (FALSE == ::Process32FirstW(Procs, &Entry))
    {
        ::Log() << L"IsProcRunning(): Process32FirstW failed.\n";
        ::CloseHandle(Procs);
        return false;
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    do
    {
        const auto exeName = Entry.szExeFile;
        if ('\000' == *exeName || ::_wcsicmp(exeName, Name))
        {
            if (sleepMsec > 0)
            {
                ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
            }
            continue;
        }
        if (!usePort)
        {
            ::CloseHandle(Procs);
            return true;
        }
        unsigned int portArg = 0;
        const auto Args = ::ReadProcessArgs(Entry.th32ProcessID, 15);
        if (sleepMsec > 0)
        {
            ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
        }
        if (::FindPort(Args, portArg) && portArg == Port)
        {
            ::CloseHandle(Procs);
            return true;
        }
        if (sleepMsec > 0)
        {
            ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
        }
    } while (::Process32NextW(Procs, &Entry) && (canSkip ? !::g_Stopping.load() : true));
    ::CloseHandle(Procs);
    return false;
}

auto TerminateProc(const wchar_t* Name, bool usePort = false, unsigned int Port = 0)
{
    const auto Procs = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (INVALID_HANDLE_VALUE == Procs)
    {
        ::Log() << L"TerminateProc(): CreateToolhelp32Snapshot failed.\n";
        return;
    }
    ::tagPROCESSENTRY32W Entry{};
    Entry.dwSize = sizeof Entry;
    if (FALSE == ::Process32FirstW(Procs, &Entry))
    {
        ::Log() << L"TerminateProc(): Process32FirstW failed.\n";
        ::CloseHandle(Procs);
        return;
    }
    do
    {
        const auto exeName = Entry.szExeFile;
        if ('\000' == *exeName || ::_wcsicmp(exeName, Name))
        {
            continue;
        }
        void* Proc = nullptr;
        const auto procId = Entry.th32ProcessID;
        if (usePort)
        {
            Proc = ::OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ,
                FALSE, procId);
        }
        else
        {
            Proc = ::OpenProcess(PROCESS_TERMINATE, FALSE, procId);
        }
        if (Proc)
        {
            if (!usePort)
            {
                ::TerminateProcess(Proc, EXIT_SUCCESS);
                ::Log() << L"TerminateProc(): Terminated a '" << Name << L"' instance (PID " << procId << L").\n";
            }
            else
            {
                const auto Args = ::ReadProcessArgs(Proc);
                unsigned int portArg = 0;
                if (::FindPort(Args, portArg) && Port == portArg)
                {
                    ::TerminateProcess(Proc, EXIT_SUCCESS);
                    ::Log() << L"TerminateProc(): Terminated a '" << Name <<
                        L"' instance (PID " << procId << L") (PORT " << Port << L").\n";
                }
                else
                {
                    ::Log() << L"TerminateProc(): Skipping a '" << Name << L"' instance (PID "
                        << procId << L"). Different port parameters or process already closing.\n";
                }
            }
            ::CloseHandle(Proc);
        }
        else
        {
            const auto Error = ::GetLastError();
            if (!usePort)
            {
                ::Log() << L"TerminateProc(): Failed opening a '" << Name << L"' instance (PID "
                    << procId << L") (PORT " << Port << L"). Error code: '" << Error << L"'.\n";
            }
            else
            {
                ::Log() << L"TerminateProc(): Failed opening a '" << Name << L"' instance (PID "
                    << procId << L"). Error code: '" << Error << L"'.\n";
            }
        }
    } while (::Process32NextW(Procs, &Entry));
    ::CloseHandle(Procs);
}

auto SetSvcState(unsigned long State, unsigned long waitHintMsec = 0)
{
    ::g_Status.dwCurrentState = State;
    ::g_Status.dwWaitHint = waitHintMsec;
    ::g_Status.dwControlsAccepted = ((State == SERVICE_STOP_PENDING || SERVICE_STOPPED == State) ?
        0 : (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN | SERVICE_ACCEPT_PRESHUTDOWN));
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

auto SvcWorker()
{
    static unsigned char Status = (unsigned char)(0);
    while (!::g_Stopping.load())
    {
        if (++Status != (unsigned char)(4))
        {
            goto skipLoop;
        }
        Status = (unsigned char)(0);
        if (!::IsProcRunning(::g_HLDS ? L"hlds.exe" : L"srcds.exe", true, ::g_svPort, true, 15))
        {
            if (::g_Stopping.load())
            {
                goto stopThreading;
            }
            if (!::IsProcRunning(L"steamcmd.exe", false, 0, true, 15))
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
                auto cmdLine = new wchar_t[SHRT_MAX];
                ::wcsncpy_s(cmdLine, SHRT_MAX, ::WidenJson("steamCmdLine").c_str(), _TRUNCATE);
                void* Token = nullptr;
                const auto steamSuccess = FALSE != (::g_asUser ? ::LogonUserW(::WidenJson("loginName").c_str(),
                    ::WidenJson("loginDomain").c_str(), ::WidenJson("loginPass").c_str(), LOGON32_LOGON_BATCH,
                    LOGON32_PROVIDER_DEFAULT, &Token) : ::DuplicateProcessToken(Token));
                if (!steamSuccess)
                {
                    delete[] cmdLine;
                    if (Token)
                    {
                        ::CloseHandle(Token);
                    }
                    if (::g_asUser)
                    {
                        ::Log() << L"SvcWorker(): ::LogonUserW failed. Can't spawn a process.\n";
                    }
                    else
                    {
                        ::Log() << L"SvcWorker(): ::DuplicateProcessToken failed. Can't spawn a process.\n";
                    }
                    if (::g_Stopping.load())
                    {
                        goto stopThreading;
                    }
                    goto skipLoop;
                }
                [[ maybe_unused ]] void* Environ = nullptr;
                if (::g_inhEnviron)
                {
                    const auto Success = FALSE != ::CreateEnvironmentBlock(&Environ, Token, FALSE);
                    if (!Success)
                    {
                        delete[] cmdLine;
                        if (Environ)
                        {
                            ::DestroyEnvironmentBlock(Environ);
                        }
                        ::CloseHandle(Token);
                        ::Log() << L"SvcWorker(): ::CreateEnvironmentBlock failed. Can't spawn a process.\n";
                        if (::g_Stopping.load())
                        {
                            goto stopThreading;
                        }
                        goto skipLoop;
                    }
                }
                [[ maybe_unused ]] ::_SECURITY_ATTRIBUTES procAttr{};
                ::SetupSecurityAttributes(procAttr, nullptr, ::g_inhProcess);
                [[ maybe_unused ]] ::_SECURITY_ATTRIBUTES thrdAttr{};
                ::SetupSecurityAttributes(thrdAttr, nullptr, ::g_inhThread);
                if (::CreateProcessAsUserW(Token, ::WidenJson("steamExePath").c_str(), cmdLine,
                    ::g_inhProcess ? (&procAttr) : nullptr, ::g_inhThread ? (&thrdAttr) : nullptr,
                    ::g_inhHandles ? TRUE : FALSE, ::g_steamFlags, Environ,
                    ::WidenJson("steamPath").c_str(), &startUpInfo, &procInfo))
                {
                    ::SetupSteam(procInfo.hProcess);
                    delete[] cmdLine;
                    while (WAIT_TIMEOUT == ::WaitForSingleObject(procInfo.hProcess, 0))
                    {
                        if (::g_Stopping.load())
                        {
                            ::CloseHandle(procInfo.hThread);
                            ::CloseHandle(procInfo.hProcess);
                            if (Environ)
                            {
                                ::DestroyEnvironmentBlock(Environ);
                            }
                            ::CloseHandle(Token);
                            ::Log() << L"SvcWorker(): Exiting even if 'steamcmd.exe' is still running.\n";
                            goto stopThreading;
                        }
                        ::std::this_thread::sleep_for(::std::chrono::milliseconds(100));
                    }
                    ::Log() << L"SvcWorker(): 'steamcmd.exe' completed.\n";
                    ::CloseHandle(procInfo.hThread);
                    ::CloseHandle(procInfo.hProcess);
                    if (Environ)
                    {
                        ::DestroyEnvironmentBlock(Environ);
                    }
                    ::CloseHandle(Token);
                }
                else
                {
                    delete[] cmdLine;
                    ::Log() << L"SvcWorker(): CreateProcessAsUserW failed for 'steamcmd.exe'.\n";
                    if (Environ)
                    {
                        ::DestroyEnvironmentBlock(Environ);
                    }
                    ::CloseHandle(Token);
                }
                if (::g_Stopping.load())
                {
                    if (::g_HLDS)
                    {
                        ::Log() << L"SvcWorker(): Won't start 'hlds.exe' to prioritize service termination.\n";
                    }
                    else
                    {
                        ::Log() << L"SvcWorker(): Won't start 'srcds.exe' to prioritize service termination.\n";
                    }
                    goto stopThreading;
                }
                if (::g_HLDS)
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
                cmdLine = new wchar_t[SHRT_MAX];
                ::wcsncpy_s(cmdLine, SHRT_MAX, ::g_svCmdLine.c_str(), _TRUNCATE);
                Token = nullptr;
                const auto serverSuccess = FALSE != (::g_asUser ? ::LogonUserW(::WidenJson("loginName").c_str(),
                    ::WidenJson("loginDomain").c_str(), ::WidenJson("loginPass").c_str(), LOGON32_LOGON_BATCH,
                    LOGON32_PROVIDER_DEFAULT, &Token) : ::DuplicateProcessToken(Token));
                if (!serverSuccess)
                {
                    delete[] cmdLine;
                    if (Token)
                    {
                        ::CloseHandle(Token);
                    }
                    if (::g_asUser)
                    {
                        ::Log() << L"SvcWorker(): ::LogonUserW failed. Can't spawn a process.\n";
                    }
                    else
                    {
                        ::Log() << L"SvcWorker(): ::DuplicateProcessToken failed. Can't spawn a process.\n";
                    }
                    if (::g_Stopping.load())
                    {
                        goto stopThreading;
                    }
                    goto skipLoop;
                }
                Environ = nullptr;
                if (::g_inhEnviron)
                {
                    const auto Success = FALSE != ::CreateEnvironmentBlock(&Environ, Token, FALSE);
                    if (!Success)
                    {
                        delete[] cmdLine;
                        if (Environ)
                        {
                            ::DestroyEnvironmentBlock(Environ);
                        }
                        ::CloseHandle(Token);
                        ::Log() << L"SvcWorker(): ::CreateEnvironmentBlock failed. Can't spawn a process.\n";
                        if (::g_Stopping.load())
                        {
                            goto stopThreading;
                        }
                        goto skipLoop;
                    }
                }
                procAttr = {};
                ::SetupSecurityAttributes(procAttr, nullptr, ::g_inhProcess);
                thrdAttr = {};
                ::SetupSecurityAttributes(thrdAttr, nullptr, ::g_inhThread);
                if (::CreateProcessAsUserW(Token, ::WidenJson("hldsExePath").c_str(), cmdLine,
                    ::g_inhProcess ? (&procAttr) : nullptr, ::g_inhThread ? (&thrdAttr) : nullptr,
                    ::g_inhHandles ? TRUE : FALSE, ::g_svFlags, Environ,
                    ::WidenJson("hldsPath").c_str(), &startUpInfo, &procInfo))
                {
                    ::SetupServer(procInfo.hProcess);
                    delete[] cmdLine;
                    if (::g_HLDS)
                    {
                        ::Log() << L"SvcWorker(): 'hlds.exe' is now running.\n";
                    }
                    else
                    {
                        ::Log() << L"SvcWorker(): 'srcds.exe' is now running.\n";
                    }
                    ::CloseHandle(procInfo.hThread);
                    ::CloseHandle(procInfo.hProcess);
                    if (Environ)
                    {
                        ::DestroyEnvironmentBlock(Environ);
                    }
                    ::CloseHandle(Token);
                }
                else
                {
                    delete[] cmdLine;
                    if (::g_HLDS)
                    {
                        ::Log() << L"SvcWorker(): CreateProcessAsUserW failed for 'hlds.exe'.\n";
                    }
                    else
                    {
                        ::Log() << L"SvcWorker(): CreateProcessAsUserW failed for 'srcds.exe'.\n";
                    }
                    if (Environ)
                    {
                        ::DestroyEnvironmentBlock(Environ);
                    }
                    ::CloseHandle(Token);
                }
            }
            else
            {
                if (::g_HLDS)
                {
                    ::Log() << L"SvcWorker(): Won't start 'hlds.exe', as 'steamcmd.exe' is currently running.\n";
                }
                else
                {
                    ::Log() << L"SvcWorker(): Won't start 'srcds.exe', as 'steamcmd.exe' is currently running.\n";
                }
            }
        }
    skipLoop:
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(1000));
    }
stopThreading:
}

auto SvcWorkerNoUpdate()
{
    static unsigned char Status = (unsigned char)(0);
    while (!::g_Stopping.load())
    {
        if (++Status != (unsigned char)(4))
        {
            goto skipLoop;
        }
        Status = (unsigned char)(0);
        if (!::IsProcRunning(::g_HLDS ? L"hlds.exe" : L"srcds.exe", true, ::g_svPort, true, 15))
        {
            if (::g_Stopping.load())
            {
                goto stopThreading;
            }
            if (::g_HLDS)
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
            auto cmdLine = new wchar_t[SHRT_MAX];
            ::wcsncpy_s(cmdLine, SHRT_MAX, ::g_svCmdLine.c_str(), _TRUNCATE);
            void* Token = nullptr;
            const auto Success = FALSE != (::g_asUser ? ::LogonUserW(::WidenJson("loginName").c_str(),
                ::WidenJson("loginDomain").c_str(), ::WidenJson("loginPass").c_str(), LOGON32_LOGON_BATCH,
                LOGON32_PROVIDER_DEFAULT, &Token) : ::DuplicateProcessToken(Token));
            if (!Success)
            {
                delete[] cmdLine;
                if (Token)
                {
                    ::CloseHandle(Token);
                }
                if (::g_asUser)
                {
                    ::Log() << L"SvcWorkerNoUpdate(): ::LogonUserW failed. Can't spawn a process.\n";
                }
                else
                {
                    ::Log() << L"SvcWorkerNoUpdate(): ::DuplicateProcessToken failed. Can't spawn a process.\n";
                }
                if (::g_Stopping.load())
                {
                    goto stopThreading;
                }
                goto skipLoop;
            }
            [[ maybe_unused ]] void* Environ = nullptr;
            if (::g_inhEnviron)
            {
                const auto Created = FALSE != ::CreateEnvironmentBlock(&Environ, Token, FALSE);
                if (!Created)
                {
                    delete[] cmdLine;
                    if (Environ)
                    {
                        ::DestroyEnvironmentBlock(Environ);
                    }
                    ::CloseHandle(Token);
                    ::Log() << L"SvcWorkerNoUpdate(): ::CreateEnvironmentBlock failed. Can't spawn a process.\n";
                    if (::g_Stopping.load())
                    {
                        goto stopThreading;
                    }
                    goto skipLoop;
                }
            }
            [[ maybe_unused ]] ::_SECURITY_ATTRIBUTES procAttr{};
            ::SetupSecurityAttributes(procAttr, nullptr, ::g_inhProcess);
            [[ maybe_unused ]] ::_SECURITY_ATTRIBUTES thrdAttr{};
            ::SetupSecurityAttributes(thrdAttr, nullptr, ::g_inhThread);
            if (::CreateProcessAsUserW(Token, ::WidenJson("hldsExePath").c_str(), cmdLine,
                ::g_inhProcess ? (&procAttr) : nullptr, ::g_inhThread ? (&thrdAttr) : nullptr,
                ::g_inhHandles ? TRUE : FALSE, ::g_svFlags, Environ,
                ::WidenJson("hldsPath").c_str(), &startUpInfo, &procInfo))
            {
                ::SetupServer(procInfo.hProcess);
                delete[] cmdLine;
                if (::g_HLDS)
                {
                    ::Log() << L"SvcWorkerNoUpdate(): 'hlds.exe' is now running.\n";
                }
                else
                {
                    ::Log() << L"SvcWorkerNoUpdate(): 'srcds.exe' is now running.\n";
                }
                ::CloseHandle(procInfo.hThread);
                ::CloseHandle(procInfo.hProcess);
                if (Environ)
                {
                    ::DestroyEnvironmentBlock(Environ);
                }
                ::CloseHandle(Token);
            }
            else
            {
                delete[] cmdLine;
                if (::g_HLDS)
                {
                    ::Log() << L"SvcWorkerNoUpdate(): CreateProcessAsUserW failed for 'hlds.exe'.\n";
                }
                else
                {
                    ::Log() << L"SvcWorkerNoUpdate(): CreateProcessAsUserW failed for 'srcds.exe'.\n";
                }
                if (Environ)
                {
                    ::DestroyEnvironmentBlock(Environ);
                }
                ::CloseHandle(Token);
            }
        }
    skipLoop:
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(500));
    }
stopThreading:
}

auto __stdcall SvcMain(unsigned long, wchar_t* [])
{
    const ::std::lock_guard < ::std::mutex > Lock(::g_mainMutex);
    ::Log() << L"SvcMain(): Beginning service initialization.\n";
    ::g_Status.dwServiceType = ::g_svcRunFlags;
    ::g_statusHandle = ::RegisterServiceCtrlHandlerExW(::g_svcName.c_str(), ::SvcCtrlHandlerEx, nullptr);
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
    ::std::thread Worker(::g_Update ? ::SvcWorker : ::SvcWorkerNoUpdate);
    ::Log() << L"SvcMain(): Thread spawned.\n";
    ::Log() << L"SvcMain(): Changing service state: SERVICE_RUNNING.\n";
    ::SetSvcState(SERVICE_RUNNING);
    ::Log() << L"SvcMain(): Service state: SERVICE_RUNNING.\n";
    ::Log() << L"SvcMain(): Waiting for the thread to complete.\n";
    Worker.join();
    ::Log() << L"SvcMain(): The thread has completed.\n";
    if (::g_HLDS)
    {
        ::Log() << L"SvcMain(): Terminating the required 'hlds.exe' instance.\n";
        ::TerminateProc(L"hlds.exe", true, ::g_svPort);
        ::Log() << L"SvcMain(): Terminated the required 'hlds.exe' instance.\n";
    }
    else
    {
        ::Log() << L"SvcMain(): Terminating the required 'srcds.exe' instance.\n";
        ::TerminateProc(L"srcds.exe", true, ::g_svPort);
        ::Log() << L"SvcMain(): Terminated the required 'srcds.exe' instance.\n";
    }
    ::Log() << L"SvcMain(): Changing service state: SERVICE_STOPPED.\n";
    ::SetSvcState(SERVICE_STOPPED);
    ::Log() << L"SvcMain(): Service state: SERVICE_STOPPED.\n";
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
            ::Log() << L"ExePath(): GetModuleFileNameW returned '0'.\n";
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
            ::Log() << L"ExePath(): GetModuleFileNameW fails continuously. Skipping.\n";
            ::SetLastError(ERROR_BUFFER_OVERFLOW);
            return {};
        }
        Path.resize((::size_t)Size * 2);
    }
endOfFunc:
    return Path;
}

auto ProgramDataPath()
{
    ::std::wstring Path{};
    wchar_t* Raw = nullptr;
    auto Res = ::SHGetKnownFolderPath(::FOLDERID_ProgramData, ::KF_FLAG_DEFAULT, nullptr, &Raw);
    if (Raw)
    {
        if (SUCCEEDED(Res))
        {
            Path = Raw;
        }
        ::CoTaskMemFree(Raw);
    }
    return Path;
}

auto InstallService(bool startNow)
{
    auto svcMgr = ::OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE);
    if (!svcMgr)
    {
        const auto Error = ::GetLastError();
        ::std::wcerr << L"OpenSCManagerW failed. Run as Admin. Error: '" << Error << L"'.\n";
        ::Log() << L"InstallService(): OpenSCManagerW failed. Run as Admin. Error: '" << Error << L"'.\n";
        return false;
    }
    const auto quotedExePath = L"\"" + ::g_exePath + L"\"";
    auto Svc = ::CreateServiceW(svcMgr, ::g_svcName.c_str(), ::g_svcDispName.c_str(), SERVICE_ALL_ACCESS,
        ::g_svcInsFlags, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, quotedExePath.c_str(),
        nullptr, nullptr, nullptr, nullptr, nullptr);
    if (!Svc)
    {
        const auto Error = ::GetLastError();
        ::CloseServiceHandle(svcMgr);
        ::std::wcerr << L"CreateServiceW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"InstallService(): CreateServiceW failed. Error: '" << Error << L"'.\n";
        return false;
    }
    ::std::wcout << L"Service successfully installed with 'SERVICE_AUTO_START'.\n";
    ::Log() << L"InstallService(): Service successfully installed with 'SERVICE_AUTO_START'.\n";
    ::_SERVICE_PRESHUTDOWN_INFO svcPreShutdownInfo{};
    svcPreShutdownInfo.dwPreshutdownTimeout = 1750;
    if (!::ChangeServiceConfig2W(Svc, SERVICE_CONFIG_PRESHUTDOWN_INFO, &svcPreShutdownInfo))
    {
        const auto Error = ::GetLastError();
        ::std::wcerr << L"ChangeServiceConfig2W failed. Error: '" << Error << L"'.\n";
        ::Log() << L"InstallService(): ChangeServiceConfig2W failed. Error: '" << Error << L"'.\n";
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

auto UninstallService()
{
    auto svcMgr = ::OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!svcMgr)
    {
        const auto Error = ::GetLastError();
        ::std::wcerr << L"OpenSCManagerW failed. Run as Admin. Error: '" << Error << L"'.\n";
        ::Log() << L"UninstallService(): OpenSCManagerW failed. Run as Admin. Error: '" << Error << L"'.\n";
        return false;
    }
    auto Svc = ::OpenServiceW(svcMgr, ::g_svcName.c_str(), SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS);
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

auto EnsureFilePath(const ::std::wstring& filePath)
{
    const auto Path = ::std::filesystem::path(filePath).parent_path();
    if (!Path.empty())
    {
        ::std::error_code errorCode{};
        ::std::filesystem::create_directories(Path, errorCode);
    }
}

int __cdecl wmain(int Args, wchar_t* Arg[])
{
    ::std::setlocale(LC_ALL, ".UTF-8");
    ::g_Stopping.store(false);
    ::g_curProc = ::GetCurrentProcess();
    for (unsigned int Iter = 1; Iter < (unsigned int)Args; Iter++)
    {
        ::g_Params = ::g_Params + Arg[Iter] + L" ";
    }
    if (!::g_Params.empty())
    {
        ::g_Params.erase(::g_Params.cend() - 1);
        ::std::transform(::g_Params.cbegin(), ::g_Params.cend(), ::g_Params.begin(), ::towlower);
    }
    ::g_exePath = ::ExePath();
    const auto pathError = ::GetLastError();
    if (::g_exePath.empty())
    {
        ::std::wcerr << L"Failed obtaining executable path. Error: '" << pathError << L"'.\n";
        return EXIT_FAILURE;
    }
    const auto Pos = ::g_exePath.find_last_of(L"\\/");
    if (Pos != ::std::wstring::npos)
    {
        ::g_cfgPath = ::g_exePath.substr(0, Pos + 1) + ::kSvcCfg;
    }
    else
    {
        ::std::wcerr << L"Invalid executable path '" << ::g_exePath
            << L"'. No '/' or '\\' found. Move the file into a folder.\n";
        return EXIT_FAILURE;
    }
    ::std::ifstream cfgFile{};
    cfgFile.imbue(::std::locale(".UTF-8"));
    cfgFile.open(::g_cfgPath, ::std::ios::in);
    if (!cfgFile.is_open())
    {
        ::std::wcerr << L"Missing JSON file: '" << ::g_cfgPath << L"'. Missing or access error.\n";
        return EXIT_FAILURE;
    }
    ::g_Config = ::nlohmann::json::parse(cfgFile, nullptr, false, true, true);
    cfgFile.close();
    if (::g_Config.empty() || ::g_Config.is_discarded() || !::g_Config.is_object())
    {
        ::std::wcerr << L"Failed parsing JSON file: '" << ::g_cfgPath << L"'. Invalid contents.\n";
        return EXIT_FAILURE;
    }
    ::g_HLDS = ::g_Config["isHLDS"].get_ref < const bool& >();
    ::g_Log = ::g_Config["logToFile"].get_ref < const bool& >();
    ::g_asUser = ::g_Config["asUser"].get_ref < const bool& >();
    ::g_Update = ::g_Config["autoUpdate"].get_ref < const bool& >();
    ::g_inhHandles = ::g_Config["inhHandles"].get_ref < const bool& >();
    ::g_inhEnviron = ::g_Config["inhEnviron"].get_ref < const bool& >();
    ::g_inhThread = ::g_Config["inhThread"].get_ref < const bool& >();
    ::g_inhProcess = ::g_Config["inhProcess"].get_ref < const bool& >();
    ::g_svCmdLine = ::WidenJson("hldsCmdLine");
    ::g_svcName = ::WidenJson("serviceName");
    ::g_svcDispName = ::WidenJson("svcDispName");
    ::g_steamFlags = ::PrepCreationFlags(::g_Config["steamFlags"].get_ref < const ::std::string& >());
    ::g_svFlags = ::PrepCreationFlags(::g_Config["serverFlags"].get_ref < const ::std::string& >());
    ::g_svcInsFlags = ::PrepServiceFlags(::g_Config["svcInsFlags"].get_ref < const ::std::string& >());
    ::g_svcRunFlags = ::PrepServiceFlags(::g_Config["svcRunFlags"].get_ref < const ::std::string& >());
    ::g_mainPrio = ::PrepPriorityFlags(::g_Config["mainPrio"].get_ref < const ::std::string& >());
    ::FindPort(::g_svCmdLine, ::g_svPort);
    if (::g_svcName.empty())
    {
        ::g_svcName = ::kSvcName;
    }
    if (::g_svcDispName.empty())
    {
        ::g_svcDispName = ::kSvcDisplayName;
    }
    if (::g_inhEnviron)
    {
        ::g_svFlags |= CREATE_UNICODE_ENVIRONMENT;
    }
    if (!::g_mainPrio)
    {
        ::g_mainPrio = NORMAL_PRIORITY_CLASS;
    }
    ::SetupSelf(::g_curProc);
    if (::g_Log)
    {
        ::g_logFilePath = ::ProgramDataPath();
        if (::g_logFilePath.empty())
        {
            ::std::wcerr << L"Failed obtaining 'Program Data' directory path. Logging disabled.\n";
            ::g_Log = false;
            goto skipLogging;
        }
        ::g_logFilePath = ::g_logFilePath + L"\\" + ::kSvcCompany
            + L"\\" + ::kSvcFolder + L"\\" + ::g_svcName + L".LOG";
        ::EnsureFilePath(::g_logFilePath);
        ::std::error_code errorCode{};
        if (::std::filesystem::exists(::g_logFilePath, errorCode))
        {
            ::std::filesystem::remove(::g_logFilePath, errorCode);
        }
        ::g_logFile.imbue(::std::locale(".UTF-8"));
        const auto Len = (unsigned int)(::g_logFilePath.length());
        const auto Stars = 8 + Len;
        for (unsigned int Star = 0; Star < Stars; Star++)
        {
            ::Log(false) << L"*";
        }
        ::Log(false) << L"\n";
        ::Log(false) << L"*** " + ::g_logFilePath + L" ***\n";
        for (unsigned int Star = 0; Star < Stars; Star++)
        {
            ::Log(false) << L"*";
        }
        ::Log(false) << L"\n";
        ::Log() << L"wmain(): Starting the app.\n";
    }
skipLogging:
    if (::g_Params.contains(L"--i-ns"))
    {
        ::Log() << L"wmain(): Installing the service without starting it: 'InstallService(false)'.\n";
        const auto Success = ::InstallService(false);
        ::Log() << L"wmain(): Returning '" << (Success ? L"EXIT_SUCCESS" : L"EXIT_FAILURE") << L"'.\n";
        if (Success)
        {
            ::std::wcout << L"Service successfully installed without being started. Returning EXIT_SUCCESS.\n";
        }
        else
        {
            ::std::wcerr << L"Failed installing the service without starting it. Returning EXIT_FAILURE.\n";
        }
        if (!::g_Params.contains(L"/q"))
        {
            ::std::wcout << L"\nPRESS ANY KEY TO EXIT.\n";
            [[ maybe_unused ]] const auto Key = ::_getwch();
        }
        return Success ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (::g_Params.contains(L"--i"))
    {
        ::Log() << L"wmain(): Installing and starting the service: 'InstallService(true)'.\n";
        const auto Success = ::InstallService(true);
        ::Log() << L"wmain(): Returning '" << (Success ? L"EXIT_SUCCESS" : L"EXIT_FAILURE") << L"'.\n";
        if (Success)
        {
            ::std::wcout << L"Service successfully installed and started. Returning EXIT_SUCCESS.\n";
        }
        else
        {
            ::std::wcerr << L"Failed installing and starting the service. Returning EXIT_FAILURE.\n";
        }
        if (!::g_Params.contains(L"/q"))
        {
            ::std::wcout << L"\nPRESS ANY KEY TO EXIT.\n";
            [[ maybe_unused ]] const auto Key = ::_getwch();
        }
        return Success ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (::g_Params.contains(L"--u"))
    {
        ::Log() << L"wmain(): Uninstalling the service: 'UninstallService()'.\n";
        const auto Success = ::UninstallService();
        ::Log() << L"wmain(): Returning '" << (Success ? L"EXIT_SUCCESS" : L"EXIT_FAILURE") << L"'.\n";
        if (Success)
        {
            ::std::wcout << L"Service successfully uninstalled. Returning EXIT_SUCCESS.\n";
        }
        else
        {
            ::std::wcerr << L"Failed uninstalling the service. Returning EXIT_FAILURE.\n";
        }
        if (!::g_Params.contains(L"/q"))
        {
            ::std::wcout << L"\nPRESS ANY KEY TO EXIT.\n";
            [[ maybe_unused ]] const auto Key = ::_getwch();
        }
        return Success ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    wchar_t Name[MAX_PATH];
    ::wcsncpy_s(Name, MAX_PATH, ::g_svcName.c_str(), _TRUNCATE);
    const ::_SERVICE_TABLE_ENTRYW svcTableEntry[]
    {
        {
            Name,
            ::SvcMain,
        },
        {
            nullptr,
            nullptr,
        },
    };
    if (!::StartServiceCtrlDispatcherW(svcTableEntry))
    {
        const ::std::lock_guard < ::std::mutex > Lock(::g_mainMutex);
        const auto Error = ::GetLastError();
        if (Error == ERROR_FAILED_SERVICE_CONTROLLER_CONNECT)
        {
            ::std::wcout << L"Usage (RUN from an ELEVATED Command Prompt or Terminal):\n"
                << L"\n"
                << L"  " << kSvcExe << L" --i    :  Install (AUTORUN @ BOOT) and START now.\n"
                << L"  " << kSvcExe << L" --i-ns :  Install (AUTORUN @ BOOT) WITHOUT starting now.\n"
                << L"  " << kSvcExe << L" --u    :  STOP and REMOVE the service.\n"
                << L"\n"
                << L"  " << kSvcExe << L" /q --i    :  Quietly install (AUTORUN @ BOOT) and START now.\n"
                << L"  " << kSvcExe << L" /q --i-ns :  Quietly install (AUTORUN @ BOOT) WITHOUT starting now.\n"
                << L"  " << kSvcExe << L" /q --u    :  Quietly STOP and REMOVE the service.\n";
            ::Log() << L"wmain(): Printed usage information.\n";
            ::Log() << L"wmain(): Exiting with 'EXIT_SUCCESS' error code.\n";
            if (!::g_Params.contains(L"/q"))
            {
                ::std::wcout << L"\nPRESS ANY KEY TO EXIT.\n";
                [[ maybe_unused ]] const auto Key = ::_getwch();
            }
            return EXIT_SUCCESS;
        }
        ::std::wcerr << L"StartServiceCtrlDispatcherW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"wmain(): StartServiceCtrlDispatcherW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"wmain(): Exiting with 'EXIT_FAILURE' error code.\n";
        return EXIT_FAILURE;
    }
    const ::std::lock_guard < ::std::mutex > Lock(::g_mainMutex);
    ::Log() << L"wmain(): StartServiceCtrlDispatcherW succeeded.\n";
    ::Log() << L"wmain(): Exiting with EXIT_SUCCESS error code.\n";
    return EXIT_SUCCESS;
}
