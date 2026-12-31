
#ifndef _WIN64
#error Only x64 (Windows) is supported.
#endif

#include <nlohmann/json.hpp>

#include <iostream>

#include <WS2tcpip.h>
#include <NTSecAPI.h>
#include <TlHelp32.h>
#include <ShlObj.h>
#include <UserEnv.h>

#include <Logging.h>
#include <ProcArgs.h>

constexpr auto kSvcBegMsec = static_cast <unsigned long> (5);
constexpr auto kSvcEndMsec = static_cast <unsigned long> (1750);

constexpr auto kSvcLoopSleepMsec = static_cast <unsigned long> (500);

constexpr auto kSvcProcArgsSleepMsec = static_cast <unsigned long> (15);
constexpr auto kSvcProcRunningSleepMsec = static_cast <unsigned long> (15);

constexpr auto kSvcQuerySleepMsec = static_cast <unsigned long> (25);

constexpr auto kSvcSvFailuresSec = static_cast <::time_t> (90);

constexpr wchar_t kSvcName[] = L"HLDS.Auto.Run.X64";
constexpr wchar_t kSvcDisplayName[] = L"HLDS.Auto.Run.X64";

constexpr wchar_t kSvcFolder[] = L"HLDS.Auto.Run.X64";
constexpr wchar_t kSvcCfg[] = L"HLDS.Auto.Run.X64.INI";
constexpr wchar_t kSvcExe[] = L"HLDS.Auto.Run.X64.EXE";

constexpr wchar_t kSvcCompany[] = L"Hattrick Industries®";

struct QueryRes
{
    bool isResponsive = false;
    long double neededTime = -1.L;
    unsigned char replyType = 0;
};

::_SERVICE_STATUS g_Status{};
::SERVICE_STATUS_HANDLE__* g_statusHandle = nullptr;
::time_t g_logWeeks = 0;
::std::atomic < bool > g_Stopping{};
::std::wstring g_svcName{};
::std::wstring g_svcDispName{};
::std::wstring g_exePath{};
::std::wstring g_cfgPath{};
::std::wstring g_Params{};
::std::wstring g_svCmdLine{};
::std::wstring g_runAs{};
::std::wstring g_runAsPass{};
::std::wstring g_grantMain{};
::std::wstring g_grantUser{};
::std::string g_Address{};
::std::mutex g_mainMutex{};
::std::locale g_Locale{};
::nlohmann::json g_Config{};
bool g_wwwSuccess = false;
bool g_HLDS = false;
bool g_Update = false;
bool g_asUser = false;
bool g_inhHandles = false;
bool g_inhEnviron = false;
bool g_inhThread = false;
bool g_inhProcess = false;
unsigned int g_svPort = 0;
unsigned int g_svBreak = 0;
unsigned long g_svFlags = 0;
unsigned long g_steamFlags = 0;
unsigned long g_svcInsFlags = 0;
unsigned long g_svcRunFlags = 0;
unsigned long g_mainPrio = 0;
unsigned short g_queryPort = 0;
unsigned short g_hangMsec = 0;
unsigned short g_dnsHangMsec = 0;
unsigned char g_maxAttempts = 0;
unsigned char g_maxFailures = 0;
void* g_curProc = nullptr;

::std::wstring PrepareDate(const ::_SYSTEMTIME& Time)
{
    static constexpr const wchar_t* const kMonths[] =
    {
        L"???", L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec",
    };
    static wchar_t Buffer[16]{};
    ::_snwprintf_s(Buffer, ARRAYSIZE(Buffer), _TRUNCATE, L"%ls %02u %04u",
        kMonths[Time.wMonth], Time.wDay, Time.wYear);
    return Buffer;
}

auto FileTime(const ::std::wstring& Path)
{
    static struct ::_stat64 Info {};
    if (::_wstat64(Path.c_str(), &Info))
    {
        return (::time_t)(-1);
    }
    return Info.st_mtime;
}

auto ProcessFile(const ::std::wstring& Path)
{
    ::DeleteFileW(Path.c_str());
}

auto EraseOldFiles(const ::std::wstring& Path, ::time_t Weeks = 4)
{
    ::_WIN32_FIND_DATAW Entry{};
    const auto Handle = ::FindFirstFileW(Path.c_str(), &Entry);
    if (Handle != INVALID_HANDLE_VALUE)
    {
        ::Log() << L"EraseOldFiles(): Processing '" << Path << L"' path.\n";
        const auto Time = ::time(nullptr) - 604800 * Weeks;
        ::std::wstring filePath{};
        do
        {
            if (!(Entry.dwFileAttributes & (FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_COMPRESSED |
                FILE_ATTRIBUTE_DEVICE | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_TEMPORARY |
                FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_REPARSE_POINT)))
            {
                filePath = Path + L"\\" + Entry.cFileName;
                if (filePath.ends_with(L".LOG"))
                {
                    const auto fileTime = ::FileTime(filePath);
                    if (Time > -1 && fileTime < Time)
                    {
                        ::ProcessFile(filePath);
                    }
                }
            }
        } while (::FindNextFileW(Handle, &Entry));
        ::FindClose(Handle);
    }
    else
    {
        ::Log() << L"EraseOldFiles(): Unable to process '" << Path << L"' path.\n";
    }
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

auto QueryDNS(const char* Address, unsigned short Port = 53, unsigned short hangMsec = 200,
    unsigned long sleepMsec = 0, bool canSkip = false, bool offlineLogging = false)
{
    const auto Sock = ::socket(AF_INET, SOCK_DGRAM, ::IPPROTO::IPPROTO_UDP);
    if (Sock == INVALID_SOCKET)
    {
        ::Log() << L"QueryDNS(): 'socket()' call failed.\n";
        return false;
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::closesocket(Sock);
        return false;
    }
    ::sockaddr_in Addr{};
    Addr.sin_family = AF_INET;
    Addr.sin_port = ::htons(Port);
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::closesocket(Sock);
        return false;
    }
    if (1 != ::inet_pton(AF_INET, Address, &Addr.sin_addr))
    {
        ::Log() << L"QueryDNS(): 'inet_pton()' call failed for '" << ::WidenString(Address) << L"'.\n";
        ::closesocket(Sock);
        return false;
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::closesocket(Sock);
        return false;
    }
    static constexpr unsigned char kPack[] =
    {
        0x13, 0x37, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 3, 'o', 'n', 'e', 3,
        'o', 'n', 'e', 3, 'o', 'n', 'e', 3, 'o', 'n', 'e', 0, 0, 1, 0, 1,
    };
    static constexpr auto kPackLen = static_cast <int> (sizeof(decltype (kPack)));
    if (::sendto(Sock, reinterpret_cast <const char*> (kPack), kPackLen, 0,
        reinterpret_cast <const ::sockaddr*> (&Addr), sizeof(decltype (Addr))) != kPackLen)
    {
        ::closesocket(Sock);
        return false;
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::closesocket(Sock);
        return false;
    }
    static ::fd_set Read{};
    FD_ZERO(&Read);
    FD_SET(Sock, &Read);
    ::timeval Time{};
    Time.tv_sec = hangMsec / 1000;
    Time.tv_usec = (hangMsec % 1000) * 1000;
    auto Success = false;
    const auto Ready = ::select(0, &Read, nullptr, nullptr, &Time) > 0;
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::closesocket(Sock);
        return Success;
    }
    if (Ready && FD_ISSET(Sock, &Read))
    {
        static unsigned char Buffer[2048]{};
        const auto Recv = ::recvfrom(Sock, reinterpret_cast <char*> (Buffer),
            sizeof(decltype (Buffer)), 0, nullptr, nullptr);
        if (sleepMsec > 0)
        {
            ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
        }
        if (canSkip && ::g_Stopping.load())
        {
            ::closesocket(Sock);
            return Success;
        }
        if (Recv > 11 && Buffer[0] == 0x13 && Buffer[1] == 0x37 && 0 != (Buffer[2] & 0x80))
        {
            Success = true;
        }
    }
    ::closesocket(Sock);
    if (offlineLogging && !Success)
    {
        ::Log() << L"QueryDNS(): No active internet connection. Either offline or 'hang msec.' too low.\n";
    }
    return Success;
}

auto QueryServer(const char* Address, unsigned short Port, unsigned short hangMsec = 200,
    unsigned long sleepMsec = 0, bool canSkip = false)
{
    ::QueryRes Res{};
    const auto Sock = ::socket(AF_INET, SOCK_DGRAM, ::IPPROTO::IPPROTO_UDP);
    if (Sock == INVALID_SOCKET)
    {
        ::Log() << L"QueryServer(): 'socket()' call failed.\n";
        return Res;
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::closesocket(Sock);
        return Res;
    }
    ::sockaddr_in Addr{};
    Addr.sin_family = AF_INET;
    Addr.sin_port = ::htons(Port);
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::closesocket(Sock);
        return Res;
    }
    if (1 != ::inet_pton(AF_INET, Address, &Addr.sin_addr))
    {
        ::Log() << L"QueryServer(): 'inet_pton()' call failed for '" << ::WidenString(Address) << L"'.\n";
        ::closesocket(Sock);
        return Res;
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::closesocket(Sock);
        return Res;
    }
    static constexpr char kQuery[] = "\x00FF\x00FF\x00FF\x00FF\x0054Source Engine Query";
    static constexpr auto kQueryLen = static_cast <int> (sizeof(decltype (kQuery)));
    const auto Begin = ::std::chrono::steady_clock::now();
    const auto Sent = ::sendto(Sock, kQuery, kQueryLen, 0,
        reinterpret_cast <const ::sockaddr*> (&Addr), sizeof(decltype (Addr)));
    if (Sent != kQueryLen)
    {
        ::closesocket(Sock);
        const auto End = ::std::chrono::steady_clock::now();
        Res.neededTime = ::std::chrono::duration < long double, ::std::milli >(End - Begin).count();
        return Res;
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::closesocket(Sock);
        const auto End = ::std::chrono::steady_clock::now();
        Res.neededTime = ::std::chrono::duration < long double, ::std::milli >(End - Begin).count();
        return Res;
    }
    static ::fd_set Read{};
    FD_ZERO(&Read);
    FD_SET(Sock, &Read);
    ::timeval Time{};
    Time.tv_sec = hangMsec / 1000;
    Time.tv_usec = (hangMsec % 1000) * 1000;
    const auto Ready = ::select(0, &Read, nullptr, nullptr, &Time) > 0;
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::closesocket(Sock);
        const auto End = ::std::chrono::steady_clock::now();
        Res.neededTime = ::std::chrono::duration < long double, ::std::milli >(End - Begin).count();
        return Res;
    }
    if (Ready && FD_ISSET(Sock, &Read))
    {
        static char Buffer[2048]{};
        ::sockaddr_in From{};
        auto fromLen = static_cast <int> (sizeof(decltype (From)));
        const auto Recv = ::recvfrom(Sock, Buffer, sizeof(decltype (Buffer)),
            0, reinterpret_cast <::sockaddr*> (&From), &fromLen);
        const auto End = ::std::chrono::steady_clock::now();
        if (sleepMsec > 0)
        {
            ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
        }
        if (canSkip && ::g_Stopping.load())
        {
            ::closesocket(Sock);
            Res.neededTime = ::std::chrono::duration < long double, ::std::milli >(End - Begin).count();
            return Res;
        }
        if (Recv > 4 &&
            static_cast <unsigned char> (Buffer[0]) == 0xFF &&
            static_cast <unsigned char> (Buffer[1]) == 0xFF &&
            static_cast <unsigned char> (Buffer[2]) == 0xFF &&
            static_cast <unsigned char> (Buffer[3]) == 0xFF)
        {
            const auto Type = static_cast <unsigned char> (Buffer[4]);
            if (Type)
            {
                Res.isResponsive = true;
                Res.replyType = Type;
                Res.neededTime = ::std::chrono::duration < long double, ::std::milli >(End - Begin).count();
            }
            else
            {
                Res.neededTime = ::std::chrono::duration < long double, ::std::milli >(End - Begin).count();
            }
        }
        else
        {
            Res.neededTime = ::std::chrono::duration < long double, ::std::milli >(End - Begin).count();
        }
    }
    else
    {
        const auto End = ::std::chrono::steady_clock::now();
        Res.neededTime = ::std::chrono::duration < long double, ::std::milli >(End - Begin).count();
    }
    ::closesocket(Sock);
    return Res;
}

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
        ::SetProcessInformation(Proc, ::PROCESS_INFORMATION_CLASS::ProcessPowerThrottling,
            &Info, sizeof(decltype (Info)));
    }
    if (alterMemPriority)
    {
        ::_MEMORY_PRIORITY_INFORMATION Info{};
        Info.MemoryPriority = memPriority;
        ::SetProcessInformation(Proc, ::PROCESS_INFORMATION_CLASS::ProcessMemoryPriority,
            &Info, sizeof(decltype (Info)));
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
    if (FALSE == ::DuplicateTokenEx(Token, MAXIMUM_ALLOWED, nullptr,
        ::SECURITY_IMPERSONATION_LEVEL::SecurityAnonymous, ::TOKEN_TYPE::TokenPrimary, &Res))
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
    secAttrib.nLength = sizeof(decltype (secAttrib));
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

auto WidenJson(const char* Key)
{
    return ::WidenString(::g_Config[Key].get_ref < const ::std::string& >());
}

auto SleepMsec(unsigned long Msec)
{
    ::std::this_thread::sleep_for(::std::chrono::milliseconds(Msec));
    return true;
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
    Entry.dwSize = sizeof(decltype (Entry));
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
        if (sleepMsec > 0)
        {
            ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
        }
        if (!usePort)
        {
            ::CloseHandle(Procs);
            return true;
        }
        unsigned int portArg = 0;
        const auto Args = ::ReadProcessArgs(Entry.th32ProcessID, ::kSvcProcArgsSleepMsec, true);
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
    Entry.dwSize = sizeof(decltype (Entry));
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

auto SetSvcState(unsigned long State, unsigned long hangMsec = 0)
{
    ::g_Status.dwCurrentState = State;
    ::g_Status.dwWaitHint = hangMsec;
    ::g_Status.dwControlsAccepted = ((State == SERVICE_STOP_PENDING || SERVICE_STOPPED == State) ?
        0 : (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN));
    ::Log() << L"SetSvcState(): Updating service state.\n";
    ::SetServiceStatus(::g_statusHandle, &::g_Status);
    ::Log() << L"SetSvcState(): Service state updated.\n";
}

auto svcCtrlCodeInfo(unsigned long ctrlCode)
{
    auto Buffer = ::std::to_wstring(ctrlCode);
    switch (ctrlCode)
    {
    case SERVICE_CONTROL_INTERROGATE:
    {
        Buffer += L" (SERVICE_CONTROL_INTERROGATE)";
        break;
    }
    case SERVICE_CONTROL_STOP:
    {
        Buffer += L" (SERVICE_CONTROL_STOP)";
        break;
    }
    case SERVICE_CONTROL_SHUTDOWN:
    {
        Buffer += L" (SERVICE_CONTROL_SHUTDOWN)";
        break;
    }
    case SERVICE_CONTROL_PRESHUTDOWN:
    {
        Buffer += L" (SERVICE_CONTROL_PRESHUTDOWN)";
        break;
    }
    case SERVICE_CONTROL_SYSTEMLOWRESOURCES:
    {
        Buffer += L" (SERVICE_CONTROL_SYSTEMLOWRESOURCES)";
        break;
    }
    case SERVICE_CONTROL_LOWRESOURCES:
    {
        Buffer += L" (SERVICE_CONTROL_LOWRESOURCES)";
        break;
    }
    case SERVICE_CONTROL_CONTINUE:
    {
        Buffer += L" (SERVICE_CONTROL_CONTINUE)";
        break;
    }
    case SERVICE_CONTROL_PAUSE:
    {
        Buffer += L" (SERVICE_CONTROL_PAUSE)";
        break;
    }
    case SERVICE_CONTROL_DEVICEEVENT:
    {
        Buffer += L" (SERVICE_CONTROL_DEVICEEVENT)";
        break;
    }
    case SERVICE_CONTROL_HARDWAREPROFILECHANGE:
    {
        Buffer += L" (SERVICE_CONTROL_HARDWAREPROFILECHANGE)";
        break;
    }
    case SERVICE_CONTROL_PARAMCHANGE:
    {
        Buffer += L" (SERVICE_CONTROL_PARAMCHANGE)";
        break;
    }
    case SERVICE_CONTROL_POWEREVENT:
    {
        Buffer += L" (SERVICE_CONTROL_POWEREVENT)";
        break;
    }
    case SERVICE_CONTROL_SESSIONCHANGE:
    {
        Buffer += L" (SERVICE_CONTROL_SESSIONCHANGE)";
        break;
    }
    case SERVICE_CONTROL_TRIGGEREVENT:
    {
        Buffer += L" (SERVICE_CONTROL_TRIGGEREVENT)";
        break;
    }
    case SERVICE_CONTROL_TIMECHANGE:
    {
        Buffer += L" (SERVICE_CONTROL_TIMECHANGE)";
        break;
    }
    default:
    {
        Buffer += L" (?)";
        break;
    }
    }
    return Buffer;
}

unsigned long __stdcall SvcCtrlHandlerEx([[ maybe_unused ]] unsigned long ctrlCode,
    [[ maybe_unused ]] unsigned long evType, [[ maybe_unused ]] void* evData, [[ maybe_unused ]] void* Ctx)
{
    ::Log() << L"SvcCtrlHandlerEx(): Received control code '" << ::svcCtrlCodeInfo(ctrlCode) << L"'.\n";
    switch (ctrlCode)
    {
    case SERVICE_CONTROL_INTERROGATE:
    {
        return NO_ERROR;
    }
    case SERVICE_CONTROL_STOP:
    case SERVICE_CONTROL_SHUTDOWN:
    {
        if (!::g_Stopping.load())
        {
            ::Log() << L"SvcCtrlHandlerEx(): Changing service state: SERVICE_STOP_PENDING.\n";
            ::SetSvcState(SERVICE_STOP_PENDING, ::kSvcEndMsec);
            ::Log() << L"SvcCtrlHandlerEx(): Service state: SERVICE_STOP_PENDING.\n";
            ::Log() << L"SvcCtrlHandlerEx(): Asking the thread to terminate, if it's already spawned.\n";
            ::g_Stopping.store(true);
            ::Log() << L"SvcCtrlHandlerEx(): The thread has been asked to terminate, if it was spawned.\n";
        }
        return NO_ERROR;
    }
    }
    return ERROR_CALL_NOT_IMPLEMENTED;
}

auto FailuresInSeconds(::std::vector < ::time_t >& Buffer, ::time_t Seconds = 60)
{
    const auto Time = ::time(nullptr) - Seconds;
    ::std::erase_if
    (
        Buffer,
        [Time]
        (::time_t Failure)
        {
            return Failure < Time;
        }
    );
    Buffer.shrink_to_fit();
    return Buffer.size();
}

auto SvcWorker()
{
    static unsigned char Status = (unsigned char)(0);
    static unsigned char queryAttempts = (unsigned char)(0);
    static ::std::vector < ::time_t > Failures{};
    static ::time_t Resume = 0;
    static bool canLog = true;
    while (!::g_Stopping.load())
    {
        if (::time(nullptr) < Resume)
        {
            goto skipLoop;
        }
        canLog = true;
        if (++Status != (unsigned char)(4))
        {
            if (::g_wwwSuccess && Status == 2 && ::g_queryPort > 0 && !::g_Address.empty() &&
                (::QueryDNS("1.1.1.1", 53, ::g_dnsHangMsec, ::kSvcQuerySleepMsec, true, true) ||
                    (::SleepMsec(::kSvcQuerySleepMsec) &&
                        ::QueryDNS("8.8.8.8", 53, ::g_dnsHangMsec, ::kSvcQuerySleepMsec, true, true))))
            {
                ::std::this_thread::sleep_for(::std::chrono::milliseconds(::kSvcQuerySleepMsec));
                const auto queryRes =
                    ::QueryServer(::g_Address.c_str(), ::g_queryPort, ::g_hangMsec, ::kSvcQuerySleepMsec, true);
                if (!queryRes.isResponsive)
                {
                    if (++queryAttempts == ::g_maxAttempts)
                    {
                        if (::IsProcRunning(::g_HLDS ? L"hlds.exe" : L"srcds.exe", true, ::g_svPort))
                        {
                            ::Log() << L"SvcWorker(): Terminating '" << (::g_HLDS ? L"hlds.exe" : L"srcds.exe")
                                << L"' (PORT '" << ::g_svPort << L"') for not being responsive '"
                                << ::g_maxAttempts << L"' times in a row.\n";
                            ::TerminateProc(::g_HLDS ? L"hlds.exe" : L"srcds.exe", true, ::g_svPort);
                            ::Log() << L"SvcWorker(): Terminated '" << (::g_HLDS ? L"hlds.exe" : L"srcds.exe")
                                << L"' (PORT '" << ::g_svPort << L"') for not being responsive '"
                                << ::g_maxAttempts << L"' times in a row.\n";
                        }
                        ::g_maxAttempts = 0;
                        queryAttempts = (unsigned char)(0);
                    }
                }
                else
                {
                    queryAttempts = (unsigned char)(0);
                }
            }
            goto skipLoop;
        }
        Status = (unsigned char)(0);
        if (!::IsProcRunning(::g_HLDS ? L"hlds.exe" : L"srcds.exe",
            true, ::g_svPort, true, ::kSvcProcRunningSleepMsec))
        {
            if (::g_Stopping.load())
            {
                goto stopThreading;
            }
            Failures.emplace_back(::time(nullptr));
            if (!::IsProcRunning(L"steamcmd.exe", false, 0, true, ::kSvcProcRunningSleepMsec))
            {
                if (::g_Stopping.load())
                {
                    goto stopThreading;
                }
                ::Log() << L"SvcWorker(): Starting 'steamcmd.exe'.\n";
                ::_STARTUPINFOW startUpInfo{};
                startUpInfo.cb = sizeof(decltype (startUpInfo));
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
                        const auto envError = ::GetLastError();
                        delete[] cmdLine;
                        if (Environ)
                        {
                            ::DestroyEnvironmentBlock(Environ);
                        }
                        ::CloseHandle(Token);
                        ::Log() << L"SvcWorker(): ::CreateEnvironmentBlock failed ("
                            << envError << L"). Can't spawn a process.\n";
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
                    ::Log() << L"SvcWorker(): Starting 'hlds.exe'.\n";
                }
                else
                {
                    ::Log() << L"SvcWorker(): Starting 'srcds.exe'.\n";
                }
                startUpInfo = {};
                startUpInfo.cb = sizeof(decltype (startUpInfo));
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
                        const auto envError = ::GetLastError();
                        delete[] cmdLine;
                        if (Environ)
                        {
                            ::DestroyEnvironmentBlock(Environ);
                        }
                        ::CloseHandle(Token);
                        ::Log() << L"SvcWorker(): ::CreateEnvironmentBlock failed ("
                            << envError << L"). Can't spawn a process.\n";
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
        if (::FailuresInSeconds(Failures, ::kSvcSvFailuresSec) >= ::g_maxFailures)
        {
            Resume = ::time(nullptr) + ::g_svBreak;
            if (canLog)
            {
                ::Log() << L"SvcWorker(): Server found stopped too many times in '" <<
                    static_cast <long double> (::kSvcSvFailuresSec) / 60.L << L" min.' (" << ::g_maxFailures
                    << L" times). Taking a '" << ::g_svBreak << L" sec.' break.\n";
                canLog = false;
            }
        }
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(::kSvcLoopSleepMsec));
    }
stopThreading:
}

auto SvcWorkerNoUpdate()
{
    static unsigned char Status = (unsigned char)(0);
    static unsigned char queryAttempts = (unsigned char)(0);
    static ::std::vector < ::time_t > Failures{};
    static ::time_t Resume = 0;
    static bool canLog = true;
    while (!::g_Stopping.load())
    {
        if (::time(nullptr) < Resume)
        {
            goto skipLoop;
        }
        canLog = true;
        if (++Status != (unsigned char)(4))
        {
            if (::g_wwwSuccess && Status == 2 && ::g_queryPort > 0 && !::g_Address.empty() &&
                (::QueryDNS("1.1.1.1", 53, ::g_dnsHangMsec, ::kSvcQuerySleepMsec, true, true) ||
                    (::SleepMsec(::kSvcQuerySleepMsec) &&
                        ::QueryDNS("8.8.8.8", 53, ::g_dnsHangMsec, ::kSvcQuerySleepMsec, true, true))))
            {
                ::std::this_thread::sleep_for(::std::chrono::milliseconds(::kSvcQuerySleepMsec));
                const auto queryRes =
                    ::QueryServer(::g_Address.c_str(), ::g_queryPort, ::g_hangMsec, ::kSvcQuerySleepMsec, true);
                if (!queryRes.isResponsive)
                {
                    if (++queryAttempts == ::g_maxAttempts)
                    {
                        if (::IsProcRunning(::g_HLDS ? L"hlds.exe" : L"srcds.exe", true, ::g_svPort))
                        {
                            ::Log() << L"SvcWorkerNoUpdate(): Terminating '" <<
                                (::g_HLDS ? L"hlds.exe" : L"srcds.exe") << L"' (PORT '" << ::g_svPort <<
                                L"') for not being responsive '" << ::g_maxAttempts << L"' times in a row.\n";
                            ::TerminateProc(::g_HLDS ? L"hlds.exe" : L"srcds.exe", true, ::g_svPort);
                            ::Log() << L"SvcWorkerNoUpdate(): Terminated '" <<
                                (::g_HLDS ? L"hlds.exe" : L"srcds.exe") << L"' (PORT '" << ::g_svPort <<
                                L"') for not being responsive '" << ::g_maxAttempts << L"' times in a row.\n";
                        }
                        ::g_maxAttempts = 0;
                        queryAttempts = (unsigned char)(0);
                    }
                }
                else
                {
                    queryAttempts = (unsigned char)(0);
                }
            }
            goto skipLoop;
        }
        Status = (unsigned char)(0);
        if (!::IsProcRunning(::g_HLDS ? L"hlds.exe" : L"srcds.exe",
            true, ::g_svPort, true, ::kSvcProcRunningSleepMsec))
        {
            if (::g_Stopping.load())
            {
                goto stopThreading;
            }
            Failures.emplace_back(::time(nullptr));
            if (::g_HLDS)
            {
                ::Log() << L"SvcWorkerNoUpdate(): Starting 'hlds.exe'.\n";
            }
            else
            {
                ::Log() << L"SvcWorkerNoUpdate(): Starting 'srcds.exe'.\n";
            }
            ::_STARTUPINFOW startUpInfo{};
            startUpInfo.cb = sizeof(decltype (startUpInfo));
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
                    const auto envError = ::GetLastError();
                    delete[] cmdLine;
                    if (Environ)
                    {
                        ::DestroyEnvironmentBlock(Environ);
                    }
                    ::CloseHandle(Token);
                    ::Log() << L"SvcWorkerNoUpdate(): ::CreateEnvironmentBlock failed ("
                        << envError << L"). Can't spawn a process.\n";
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
        if (::FailuresInSeconds(Failures, ::kSvcSvFailuresSec) >= ::g_maxFailures)
        {
            Resume = ::time(nullptr) + ::g_svBreak;
            if (canLog)
            {
                ::Log() << L"SvcWorkerNoUpdate(): Server found stopped too many times in '" <<
                    static_cast <long double> (::kSvcSvFailuresSec) / 60.L << L" min.' (" << ::g_maxFailures
                    << L" times). Taking a '" << ::g_svBreak << L" sec.' break.\n";
                canLog = false;
            }
        }
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(::kSvcLoopSleepMsec));
    }
stopThreading:
}

auto __stdcall SvcMain([[ maybe_unused ]] unsigned long Args, [[ maybe_unused ]] wchar_t* Arg[])
{
    [[ maybe_unused ]] const ::std::lock_guard < ::std::mutex > Lock(::g_mainMutex);
    [[ maybe_unused ]] ::std::optional < ::std::thread > Worker{};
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
    if (::g_Status.dwCurrentState == SERVICE_STOP_PENDING || ::g_Stopping.load())
    {
        goto endOfMain;
    }
    ::Log() << L"SvcMain(): Changing service state: SERVICE_START_PENDING.\n";
    ::SetSvcState(SERVICE_START_PENDING, ::kSvcBegMsec);
    ::Log() << L"SvcMain(): Service state: SERVICE_START_PENDING.\n";
    if (::g_Status.dwCurrentState == SERVICE_STOP_PENDING || ::g_Stopping.load())
    {
        goto endOfMain;
    }
    ::Log() << L"SvcMain(): Preparing to spawn the thread.\n";
    Worker.emplace(::g_Update ? ::SvcWorker : ::SvcWorkerNoUpdate);
    ::Log() << L"SvcMain(): Thread spawned.\n";
    if (::g_Status.dwCurrentState == SERVICE_STOP_PENDING || ::g_Stopping.load())
    {
        ::Log() << L"SvcMain(): Waiting for the thread to complete.\n";
        Worker->join();
        ::Log() << L"SvcMain(): The thread has completed.\n";
        goto endOfMain;
    }
    ::Log() << L"SvcMain(): Changing service state: SERVICE_RUNNING.\n";
    ::SetSvcState(SERVICE_RUNNING);
    ::Log() << L"SvcMain(): Service state: SERVICE_RUNNING.\n";
    if (::g_Status.dwCurrentState == SERVICE_STOP_PENDING || ::g_Stopping.load())
    {
        ::Log() << L"SvcMain(): Waiting for the thread to complete.\n";
        Worker->join();
        ::Log() << L"SvcMain(): The thread has completed.\n";
        goto endOfMain;
    }
    ::Log() << L"SvcMain(): Waiting for the thread to complete.\n";
    Worker->join();
    ::Log() << L"SvcMain(): The thread has completed.\n";
endOfMain:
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
    auto Res = ::SHGetKnownFolderPath(::FOLDERID_ProgramData,
        ::KNOWN_FOLDER_FLAG::KF_FLAG_DEFAULT, nullptr, &Raw);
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

auto UserNameToSid(const ::std::wstring& User, void*& Res, ::std::wstring* resDomain = nullptr)
{
    unsigned long sidSize = 0;
    unsigned long domainSize = 0;
    auto Type = ::SID_NAME_USE::SidTypeUnknown;
    ::LookupAccountNameW(nullptr, User.c_str(), nullptr, &sidSize, nullptr, &domainSize, &Type);
    const auto queryError = ::GetLastError();
    if (queryError != ERROR_INSUFFICIENT_BUFFER)
    {
        ::std::wcerr << L"UserNameToSid(): LookupAccountNameW size query failed: '" << queryError << L"'.\n";
        ::Log() << L"UserNameToSid(): LookupAccountNameW size query failed: '" << queryError << L"'.\n";
        return false;
    }
    if (sidSize < 1)
    {
        ::std::wcerr << L"UserNameToSid(): LookupAccountNameW size query resulted in zero bytes.\n";
        ::Log() << L"UserNameToSid(): LookupAccountNameW size query resulted in zero bytes.\n";
        return false;
    }
    const auto Sid = ::LocalAlloc(LMEM_FIXED, sidSize);
    if (!Sid)
    {
        const auto allocError = ::GetLastError();
        ::std::wcerr << L"UserNameToSid(): LocalAlloc failed: '" << allocError << L"'.\n";
        ::Log() << L"UserNameToSid(): LocalAlloc failed: '" << allocError << L"'.\n";
        return false;
    }
    ::std::wstring Domain(domainSize > 0 ? domainSize : 1, L'\000');
    if (FALSE == ::LookupAccountNameW(nullptr, User.c_str(), Sid, &sidSize, Domain.data(), &domainSize, &Type))
    {
        const auto Error = ::GetLastError();
        ::std::wcerr << L"UserNameToSid(): LookupAccountNameW failed: '" << Error << L"'.\n";
        ::Log() << L"UserNameToSid(): LookupAccountNameW failed: '" << Error << L"'.\n";
        ::LocalFree(Sid);
        return false;
    }
    if (resDomain)
    {
        *resDomain = Domain;
    }
    Res = Sid;
    return true;
}

auto AddBatchAccess(const ::std::wstring& User)
{
    void* Sid = nullptr;
    ::std::wstring Domain{};
    if (!::UserNameToSid(User, Sid, &Domain))
    {
        const auto Error = ::GetLastError();
        if (Sid)
        {
            ::LocalFree(Sid);
        }
        ::std::wcerr << L"AddBatchAccess(): UserNameToSid failed: '"
            << Error << L"'. Domain: '" << Domain << L"'.\n";
        ::Log() << L"AddBatchAccess(): UserNameToSid failed: '"
            << Error << L"'. Domain: '" << Domain << L"'.\n";
        return false;
    }
    ::_LSA_OBJECT_ATTRIBUTES objAttr{};
    objAttr.Length = sizeof(decltype (objAttr));
    void* Policy = nullptr;
    const auto openStatus =
        ::LsaOpenPolicy(nullptr, &objAttr, POLICY_CREATE_ACCOUNT | POLICY_LOOKUP_NAMES, &Policy);
    if (openStatus)
    {
        const auto winError = ::LsaNtStatusToWinError(openStatus);
        if (Policy)
        {
            ::LsaClose(Policy);
        }
        ::std::wcerr << L"AddBatchAccess(): LsaOpenPolicy failed. Windows error: '"
            << winError << L"' (NTSTATUS 0x" << ::std::hex << openStatus << L").\n";
        ::Log() << L"AddBatchAccess(): LsaOpenPolicy failed. Windows error: '"
            << winError << L"' (NTSTATUS 0x" << ::std::hex << openStatus << L").\n";
        ::LocalFree(Sid);
        return false;
    }
    wchar_t Access[32]{};
    ::wcsncpy_s(Access, ARRAYSIZE(Access), L"SeBatchLogonRight", _TRUNCATE);
    const auto accessLen = ::wcslen(Access);
    ::_LSA_UNICODE_STRING Info{};
    Info.Buffer = Access;
    Info.Length = static_cast <unsigned short> (accessLen * sizeof(decltype (Access[0])));
    Info.MaximumLength = static_cast <unsigned short> ((accessLen + 1) * sizeof(decltype (Access[0])));
    const auto addStatus = ::LsaAddAccountRights(Policy, Sid, &Info, 1);
    ::LsaClose(Policy);
    ::LocalFree(Sid);
    if (addStatus)
    {
        const auto winError = ::LsaNtStatusToWinError(addStatus);
        ::std::wcerr << L"AddBatchAccess(): LsaAddAccountRights failed. Windows error: '"
            << winError << L"' (NTSTATUS 0x" << ::std::hex << addStatus << L").\n";
        ::Log() << L"AddBatchAccess(): LsaAddAccountRights failed. Windows error: '"
            << winError << L"' (NTSTATUS 0x" << ::std::hex << addStatus << L").\n";
        return false;
    }
    return true;
}

auto InstallService(bool startNow)
{
    auto svcMgr = ::OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE);
    if (!svcMgr)
    {
        const auto Error = ::GetLastError();
        ::std::wcerr << L"InstallService(): OpenSCManagerW failed. Run as Admin. Error: '" << Error << L"'.\n";
        ::Log() << L"InstallService(): OpenSCManagerW failed. Run as Admin. Error: '" << Error << L"'.\n";
        return false;
    }
    const auto quotedExePath = L"\"" + ::g_exePath + L"\" /auto";
    auto Svc = ::CreateServiceW(svcMgr, ::g_svcName.c_str(), ::g_svcDispName.c_str(), SERVICE_ALL_ACCESS,
        ::g_svcInsFlags, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, quotedExePath.c_str(),
        nullptr, nullptr, nullptr, nullptr, nullptr);
    if (!Svc)
    {
        const auto Error = ::GetLastError();
        ::CloseServiceHandle(svcMgr);
        ::std::wcerr << L"InstallService(): CreateServiceW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"InstallService(): CreateServiceW failed. Error: '" << Error << L"'.\n";
        return false;
    }
    ::std::wcout << L"InstallService(): Service successfully installed with 'SERVICE_AUTO_START'.\n";
    ::Log() << L"InstallService(): Service successfully installed with 'SERVICE_AUTO_START'.\n";
    if (::g_runAs.empty())
    {
        ::std::wcout << L"InstallService(): Service has been configured to log on as 'SYSTEM'.\n";
        ::Log() << L"InstallService(): Service has been configured to log on as 'SYSTEM'.\n";
    }
    else
    {
        const auto Success = FALSE != ::ChangeServiceConfigW(Svc, SERVICE_NO_CHANGE,
            SERVICE_NO_CHANGE, SERVICE_NO_CHANGE, nullptr, nullptr, nullptr, nullptr,
            ::g_runAs.c_str(), ::g_runAsPass.c_str(), nullptr);
        if (!Success)
        {
            auto Error = ::GetLastError();
            if (Error == ERROR_INVALID_SERVICE_ACCOUNT)
            {
                const auto runAsWithDomain = L".\\" + ::g_runAs;
                const auto Succeeded = FALSE != ::ChangeServiceConfigW(Svc, SERVICE_NO_CHANGE,
                    SERVICE_NO_CHANGE, SERVICE_NO_CHANGE, nullptr, nullptr, nullptr, nullptr,
                    runAsWithDomain.c_str(), ::g_runAsPass.c_str(), nullptr);
                if (Succeeded)
                {
                    ::std::wcout << L"InstallService(): Service was configured to log on as '"
                        << ::g_runAs << L"'.\n";
                    ::Log() << L"InstallService(): Service was configured to log on as '"
                        << ::g_runAs << L"'.\n";
                }
                else
                {
                    Error = ::GetLastError();
                    ::std::wcerr << L"InstallService(): ChangeServiceConfigW failed. Error: '" << Error
                        << L"'. Because of this error, service will simply log on as 'SYSTEM'.\n";
                    ::Log() << L"InstallService(): ChangeServiceConfigW failed. Error: '" << Error
                        << L"'. Because of this error, service will simply log on as 'SYSTEM'.\n";
                }
            }
            else
            {
                ::std::wcerr << L"InstallService(): ChangeServiceConfigW failed. Error: '" << Error
                    << L"'. Because of this error, service will simply log on as 'SYSTEM'.\n";
                ::Log() << L"InstallService(): ChangeServiceConfigW failed. Error: '" << Error
                    << L"'. Because of this error, service will simply log on as 'SYSTEM'.\n";
            }
        }
        else
        {
            ::std::wcout << L"InstallService(): Service was configured to log on as '" << ::g_runAs << L"'.\n";
            ::Log() << L"InstallService(): Service was configured to log on as '" << ::g_runAs << L"'.\n";
        }
    }
    if (startNow)
    {
        if (!::StartServiceW(Svc, 0, nullptr))
        {
            const auto Error = ::GetLastError();
            if (Error != ERROR_SERVICE_ALREADY_RUNNING)
            {
                ::std::wcerr << L"InstallService(): StartServiceW failed. Error: '" << Error << L"'.\n";
                ::Log() << L"InstallService(): StartServiceW failed. Error: '" << Error << L"'.\n";
            }
            else
            {
                ::std::wcout << L"InstallService(): Won't start the service: it's already running.\n";
                ::Log() << L"InstallService(): Won't start the service: it's already running.\n";
            }
        }
        else
        {
            ::std::wcout << L"InstallService(): Service successfully started.\n";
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
        ::std::wcerr << L"UninstallService(): OpenSCManagerW failed. Run as Admin. Error: '" << Error << L"'.\n";
        ::Log() << L"UninstallService(): OpenSCManagerW failed. Run as Admin. Error: '" << Error << L"'.\n";
        return false;
    }
    auto Svc = ::OpenServiceW(svcMgr, ::g_svcName.c_str(), SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS);
    if (!Svc)
    {
        const auto Error = ::GetLastError();
        ::CloseServiceHandle(svcMgr);
        ::std::wcerr << L"UninstallService(): OpenServiceW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"UninstallService(): OpenServiceW failed. Error: '" << Error << L"'.\n";
        return false;
    }
    unsigned long bytesNeeded = 0;
    ::_SERVICE_STATUS_PROCESS svcStatusProc{};
    if (::QueryServiceStatusEx(Svc, ::SC_STATUS_TYPE::SC_STATUS_PROCESS_INFO,
        reinterpret_cast <unsigned char*> (&svcStatusProc), sizeof(decltype (svcStatusProc)),
        &bytesNeeded) && svcStatusProc.dwCurrentState != SERVICE_STOPPED)
    {
        if (svcStatusProc.dwCurrentState != SERVICE_STOP_PENDING)
        {
            ::_SERVICE_STATUS svcStatus{};
            ::ControlService(Svc, SERVICE_CONTROL_STOP, &svcStatus);
        }
        static constexpr auto kTries = static_cast <unsigned char>
            (static_cast <long double> (::kSvcEndMsec) / 100.L + 2.5L);
        for (unsigned char Iter = 0; Iter < kTries; ++Iter)
        {
            ::std::this_thread::sleep_for(::std::chrono::milliseconds(100));
            if (!::QueryServiceStatusEx(Svc, ::SC_STATUS_TYPE::SC_STATUS_PROCESS_INFO,
                reinterpret_cast <unsigned char*>(&svcStatusProc), sizeof(decltype (svcStatusProc)),
                &bytesNeeded) || svcStatusProc.dwCurrentState == SERVICE_STOPPED)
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
        ::std::wcerr << L"UninstallService(): DeleteService failed. Error: '" << Error << L"'.\n";
        ::Log() << L"UninstallService(): DeleteService failed. Error: '" << Error << L"'.\n";
        return false;
    }
    ::std::wcout << L"UninstallService(): Service successfully uninstalled.\n";
    ::Log() << L"UninstallService(): Service successfully uninstalled.\n";
    return true;
}

auto EnsureDirPath(const ::std::wstring& Path)
{
    [[ maybe_unused ]] ::std::error_code errorCode{};
    ::std::filesystem::create_directories(Path, errorCode);
}

auto WideToLower(::std::wstring& Buffer)
{
    for (auto& Char : Buffer)
    {
        Char = (wchar_t) ::towlower((unsigned short)Char);
    }
}

auto LogFatal(const ::std::wostringstream& Message, bool useFullPath = true)
{
    ::std::wofstream File{};
    File.imbue(::g_Locale);
    ::_SYSTEMTIME Time{};
    ::GetLocalTime(&Time);
    const auto Date = ::PrepareDate(Time);
    if (!useFullPath)
    {
        const ::std::wstring filePath = filePath + L"FATAL-" + ::kSvcName + L" (" + Date + L").LOG";
        File.open(filePath, ::std::wofstream::out | ::std::wofstream::app);
    }
    else
    {
        const auto filePath = ::g_exePath.substr(0, ::g_exePath.find_last_of(L"\\/") + 1) +
            L"FATAL-" + ::kSvcName + L" (" + Date + L").LOG";
        File.open(filePath, ::std::wofstream::out | ::std::wofstream::app);
    }
    if (!File.is_open())
    {
        return;
    }
    wchar_t Buffer[32]{};
    ::_snwprintf_s(Buffer, ARRAYSIZE(Buffer), _TRUNCATE, L"[%ls @ %02u:%02u:%02u.%03u] ",
        Date.c_str(), Time.wHour, Time.wMinute, Time.wSecond, Time.wMilliseconds);
    File << Buffer << Message.str();
    File.close();
}

int __cdecl wmain([[ maybe_unused ]] int Args, [[ maybe_unused ]] const wchar_t* Arg[],
    [[ maybe_unused ]] const wchar_t* Environ[])
{
    ::setlocale(LC_ALL, ".UTF-8");
    ::g_Locale = ::std::locale(".UTF-8");
    ::g_Stopping.store(false);
    ::g_curProc = ::GetCurrentProcess();
    for (unsigned int Iter = 1; Iter < (unsigned int)Args; Iter++)
    {
        ::g_Params = ::g_Params + Arg[Iter] + L" ";
    }
    if (!::g_Params.empty())
    {
        ::g_Params.erase(::g_Params.cend() - 1);
        ::WideToLower(::g_Params);
    }
    ::g_exePath = ::ExePath();
    const auto pathError = ::GetLastError();
    if (::g_exePath.empty())
    {
        ::std::wcerr << L"wmain(): Failed obtaining executable path. Error: '"
            << pathError << L"'. Exiting with 'EXIT_FAILURE' error code.\n";
        ::std::wostringstream Fatal{};
        Fatal << L"wmain(): Failed obtaining executable path. Error: '"
            << pathError << L"'. Exiting with 'EXIT_FAILURE' error code.\n";
        ::LogFatal(Fatal, false);
        return EXIT_FAILURE;
    }
    const auto Pos = ::g_exePath.find_last_of(L"\\/");
    if (Pos != ::std::wstring::npos)
    {
        ::g_cfgPath = ::g_exePath.substr(0, Pos + 1) + ::kSvcCfg;
    }
    else
    {
        ::std::wcerr << L"wmain(): Invalid executable path '" << ::g_exePath <<
            L"'. No '/' or '\\' found. Move the file into a folder. " <<
            L"Exiting with 'EXIT_FAILURE' error code.\n";
        ::std::wostringstream Fatal{};
        Fatal << L"wmain(): Invalid executable path '" << ::g_exePath <<
            L"'. No '/' or '\\' found. Move the file into a folder. " <<
            L"Exiting with 'EXIT_FAILURE' error code.\n";
        ::LogFatal(Fatal, false);
        return EXIT_FAILURE;
    }
    ::std::ifstream cfgFile{};
    cfgFile.imbue(::g_Locale);
    cfgFile.open(::g_cfgPath, ::std::ios::in);
    if (!cfgFile.is_open())
    {
        ::std::wcerr << L"wmain(): Missing JSON file: '" << ::g_cfgPath <<
            L"'. Missing or access error. Exiting with 'EXIT_FAILURE' error code.\n";
        ::std::wostringstream Fatal{};
        Fatal << L"wmain(): Missing JSON file: '" << ::g_cfgPath <<
            L"'. Missing or access error. Exiting with 'EXIT_FAILURE' error code.\n";
        ::LogFatal(Fatal);
        return EXIT_FAILURE;
    }
    ::g_Config = ::nlohmann::json::parse(cfgFile, nullptr, false, true, true);
    cfgFile.close();
    if (::g_Config.empty() || ::g_Config.is_discarded() || !::g_Config.is_object())
    {
        ::std::wcerr << L"wmain(): Failed parsing JSON file: '" << ::g_cfgPath <<
            L"'. Invalid contents. Exiting with 'EXIT_FAILURE' error code.\n";
        ::std::wostringstream Fatal{};
        Fatal << L"wmain(): Failed parsing JSON file: '" << ::g_cfgPath <<
            L"'. Invalid contents. Exiting with 'EXIT_FAILURE' error code.\n";
        ::LogFatal(Fatal);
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
    ::g_queryPort = static_cast <unsigned short>
        (::g_Config["queryPort"].get_ref < ::nlohmann::json::number_unsigned_t& >());
    ::g_hangMsec = static_cast <unsigned short>
        (::g_Config["hangMsec"].get_ref < ::nlohmann::json::number_unsigned_t& >());
    ::g_dnsHangMsec = static_cast <unsigned short>
        (::g_Config["dnsHangMsec"].get_ref < ::nlohmann::json::number_unsigned_t& >());
    ::g_maxAttempts = static_cast <unsigned char>
        (::g_Config["maxAttempts"].get_ref < ::nlohmann::json::number_unsigned_t& >());
    ::g_maxFailures = static_cast <unsigned char>
        (::g_Config["maxFailures"].get_ref < ::nlohmann::json::number_unsigned_t& >());
    ::g_svBreak = static_cast <unsigned int>
        (::g_Config["svBreak"].get_ref < ::nlohmann::json::number_unsigned_t& >());
    ::g_logWeeks = static_cast <::time_t>
        (::g_Config["logWeeks"].get_ref < ::nlohmann::json::number_unsigned_t& >());
    ::g_Address = ::g_Config["queryAddr"].get_ref < const ::std::string& >();
    ::g_svCmdLine = ::WidenJson("hldsCmdLine");
    ::g_svcName = ::WidenJson("serviceName");
    ::g_svcDispName = ::WidenJson("svcDispName");
    ::g_runAs = ::WidenJson("runAs");
    ::g_runAsPass = ::WidenJson("runAsPass");
    ::g_grantMain = ::WidenJson("grantMain");
    ::g_grantUser = ::WidenJson("grantAccess");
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
    auto grantedMain = false;
    auto grantedUser = false;
    if (!::g_Params.contains(L"/auto") && ::g_Params.contains(L"--i") && !::g_Params.contains(L"--u"))
    {
        if (!::g_grantMain.empty())
        {
            if (!::AddBatchAccess(::g_grantMain))
            {
                ::std::wcerr << L"wmain(): Failed granting 'Log on as a batch job' access to '" <<
                    ::g_grantMain << L"' in `secpol.msc`. Exiting with 'EXIT_FAILURE' error code.\n";
                ::std::wostringstream Fatal{};
                Fatal << L"wmain(): Failed granting 'Log on as a batch job' access to '" <<
                    ::g_grantMain << L"' in `secpol.msc`. Exiting with 'EXIT_FAILURE' error code.\n";
                ::LogFatal(Fatal);
                return EXIT_FAILURE;
            }
            else
            {
                ::std::wcout << L"wmain(): Granted 'Log on as a batch job' access to '"
                    << ::g_grantMain << L"' in `secpol.msc`.\n";
                grantedMain = true;
            }
        }
        if (!::g_grantUser.empty())
        {
            if (!::AddBatchAccess(::g_grantUser))
            {
                ::std::wcerr << L"wmain(): Failed granting 'Log on as a batch job' access to '" <<
                    ::g_grantUser << L"' in `secpol.msc`. Exiting with 'EXIT_FAILURE' error code.\n";
                ::std::wostringstream Fatal{};
                Fatal << L"wmain(): Failed granting 'Log on as a batch job' access to '" <<
                    ::g_grantUser << L"' in `secpol.msc`. Exiting with 'EXIT_FAILURE' error code.\n";
                ::LogFatal(Fatal);
                return EXIT_FAILURE;
            }
            else
            {
                ::std::wcout << L"wmain(): Granted 'Log on as a batch job' access to '"
                    << ::g_grantUser << L"' in `secpol.msc`.\n";
                grantedUser = true;
            }
        }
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
        ::g_logDirPath = ::ProgramDataPath();
        if (::g_logDirPath.empty())
        {
            ::std::wcerr << L"wmain(): Failed obtaining 'Program Data' directory path. Logging disabled.\n";
            ::g_Log = false;
            goto skipLogging;
        }
        ::g_logDirPath = ::g_logDirPath + L"\\" + ::kSvcCompany + L"\\" + ::kSvcFolder;
        ::EnsureDirPath(::g_logDirPath);
        ::_SYSTEMTIME Time{};
        ::GetSystemTime(&Time);
        ::g_logFilePath += ::g_logDirPath + L"\\" + ::g_svcName + L" (" + ::PrepareDate(Time) + L").LOG";
        ::g_logFile.imbue(::g_Locale);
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
        if (grantedMain)
        {
            ::Log() << L"wmain(): Granted 'Log on as a batch job' access to '"
                << ::g_grantMain << L"' in `secpol.msc`.\n";
        }
        if (grantedUser)
        {
            ::Log() << L"wmain(): Granted 'Log on as a batch job' access to '"
                << ::g_grantUser << L"' in `secpol.msc`.\n";
        }
        ::EraseOldFiles(::g_logDirPath, ::g_logWeeks);
    }
skipLogging:
    if (::g_Params.contains(L"--i-ns"))
    {
        ::Log() << L"wmain(): Installing the service without starting it: 'InstallService(false)'.\n";
        const auto Success = ::InstallService(false);
        ::Log() << L"wmain(): Returning '" << (Success ? L"EXIT_SUCCESS" : L"EXIT_FAILURE") << L"'.\n";
        if (Success)
        {
            ::std::wcout << L"wmain(): Service successfully installed without being started. "
                << L"Returning 'EXIT_SUCCESS'.\n";
        }
        else
        {
            ::std::wcerr << L"wmain(): Failed installing the service without starting it. "
                << L"Returning 'EXIT_FAILURE'.\n";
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
            ::std::wcout << L"wmain(): Service successfully installed and started. Returning 'EXIT_SUCCESS'.\n";
        }
        else
        {
            ::std::wcerr << L"wmain(): Failed installing and starting the service. Returning 'EXIT_FAILURE'.\n";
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
            ::std::wcout << L"wmain(): Service successfully uninstalled. Returning 'EXIT_SUCCESS'.\n";
        }
        else
        {
            ::std::wcerr << L"wmain(): Failed uninstalling the service. Returning 'EXIT_FAILURE'.\n";
        }
        if (!::g_Params.contains(L"/q"))
        {
            ::std::wcout << L"\nPRESS ANY KEY TO EXIT.\n";
            [[ maybe_unused ]] const auto Key = ::_getwch();
        }
        return Success ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    ::WSAData WWW{};
    ::g_wwwSuccess = 0 == ::WSAStartup(MAKEWORD(2, 2), &WWW);
    if (!::g_wwwSuccess)
    {
        const auto wwwError = ::WSAGetLastError();
        ::std::wcerr << L"wmain(): WSAStartup failed ('" << wwwError <<
            L"'). Continuing without network-related queries.\n";
        ::Log() << L"wmain(): WSAStartup failed ('" << wwwError <<
            L"'). Continuing without network-related queries.\n";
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
        [[ maybe_unused ]] const ::std::lock_guard < ::std::mutex > Lock(::g_mainMutex);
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
            if (::g_wwwSuccess)
            {
                ::WSACleanup();
            }
            return EXIT_SUCCESS;
        }
        ::std::wcerr << L"wmain(): StartServiceCtrlDispatcherW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"wmain(): StartServiceCtrlDispatcherW failed. Error: '" << Error << L"'.\n";
        ::Log() << L"wmain(): Exiting with 'EXIT_FAILURE' error code.\n";
        if (::g_wwwSuccess)
        {
            ::WSACleanup();
        }
        return EXIT_FAILURE;
    }
    [[ maybe_unused ]] const ::std::lock_guard < ::std::mutex > Lock(::g_mainMutex);
    ::Log() << L"wmain(): StartServiceCtrlDispatcherW succeeded.\n";
    ::Log() << L"wmain(): Exiting with 'EXIT_SUCCESS' error code.\n";
    if (::g_wwwSuccess)
    {
        ::WSACleanup();
    }
    return EXIT_SUCCESS;
}
