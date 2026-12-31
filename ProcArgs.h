
#pragma once

#include <mutex>
#include <string>

extern ::std::atomic < bool > g_Stopping;

::std::wstring ReadProcessArgs(unsigned long procId, unsigned long sleepMsec = 0, bool canSkip = false);
::std::wstring ReadProcessArgs(void*& Proc, unsigned long sleepMsec = 0, bool canSkip = false);
