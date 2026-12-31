
#ifndef _WIN64
#error Only x64 (Windows) is supported.
#endif

#include <ProcArgs.h>

#include <mutex>

#include <Windows.h>
#include <winternl.h>

::std::wstring ReadProcessArgs(unsigned long procId, unsigned long sleepMsec, bool canSkip)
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
    if (canSkip && ::g_Stopping.load())
    {
        ::CloseHandle(Proc);
        return {};
    }
    ::_PROCESS_BASIC_INFORMATION Info{};
    if (!NT_SUCCESS(::NtQueryInformationProcess(Proc, ::PROCESSINFOCLASS::ProcessBasicInformation,
        &Info, sizeof(decltype (Info)), nullptr)) || !Info.PebBaseAddress)
    {
        ::CloseHandle(Proc);
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::CloseHandle(Proc);
        return {};
    }
    ::size_t argsBase = 0;
    if (!::ReadProcessMemory(Proc, reinterpret_cast <const unsigned char*> (Info.PebBaseAddress) + 32,
        &argsBase, sizeof(decltype (argsBase)), nullptr) || !argsBase)
    {
        ::CloseHandle(Proc);
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::CloseHandle(Proc);
        return {};
    }
    const auto argsAddr = reinterpret_cast <const unsigned char*> (argsBase);
    unsigned short Size = 0;
    if (!::ReadProcessMemory(Proc, argsAddr + 112, &Size, sizeof(decltype (Size)), nullptr) || !Size)
    {
        ::CloseHandle(Proc);
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::CloseHandle(Proc);
        return {};
    }
    ::size_t bufBase = 0;
    if (!::ReadProcessMemory(Proc, argsAddr + 120, &bufBase, sizeof(decltype (bufBase)), nullptr) || !bufBase)
    {
        ::CloseHandle(Proc);
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        ::CloseHandle(Proc);
        return {};
    }
    ::std::wstring Res(Size / sizeof(::std::wstring::value_type), L'\000');
    if (!::ReadProcessMemory(Proc, reinterpret_cast <const void*> (bufBase), Res.data(), Size, nullptr))
    {
        ::CloseHandle(Proc);
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        return {};
    }
    ::CloseHandle(Proc);
    return Res;
}

::std::wstring ReadProcessArgs(void*& Proc, unsigned long sleepMsec, bool canSkip)
{
    ::_PROCESS_BASIC_INFORMATION Info{};
    if (!NT_SUCCESS(::NtQueryInformationProcess(Proc, ::PROCESSINFOCLASS::ProcessBasicInformation,
        &Info, sizeof(decltype (Info)), nullptr)) || !Info.PebBaseAddress)
    {
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        return {};
    }
    ::size_t argsBase = 0;
    if (!::ReadProcessMemory(Proc, reinterpret_cast <const unsigned char*> (Info.PebBaseAddress) + 32,
        &argsBase, sizeof(decltype (argsBase)), nullptr) || !argsBase)
    {
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        return {};
    }
    const auto argsAddr = reinterpret_cast <const unsigned char*> (argsBase);
    unsigned short Size = 0;
    if (!::ReadProcessMemory(Proc, argsAddr + 112, &Size, sizeof(decltype (Size)), nullptr) || !Size)
    {
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        return {};
    }
    ::size_t bufBase = 0;
    if (!::ReadProcessMemory(Proc, argsAddr + 120, &bufBase, sizeof(decltype (bufBase)), nullptr) || !bufBase)
    {
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        return {};
    }
    ::std::wstring Res(Size / sizeof(::std::wstring::value_type), L'\000');
    if (!::ReadProcessMemory(Proc, reinterpret_cast <const void*> (bufBase), Res.data(), Size, nullptr))
    {
        return {};
    }
    if (sleepMsec > 0)
    {
        ::std::this_thread::sleep_for(::std::chrono::milliseconds(sleepMsec));
    }
    if (canSkip && ::g_Stopping.load())
    {
        return {};
    }
    return Res;
}
