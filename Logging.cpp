
#ifndef _WIN64
#error Only x64 (Windows) is supported.
#endif

#include <Logging.h>

bool g_Log = false;
::std::mutex g_logMutex{};
::std::wofstream g_logFile{};
::std::wstring g_logFilePath{};
::std::wstring g_logDirPath{};
