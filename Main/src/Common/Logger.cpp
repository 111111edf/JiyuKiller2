#include "Logger.h"
#include "logger/LiteLog.hpp"
namespace _Logger {
std::string MakeLogFilePath(const std::string& baseName) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    char name[512];
    _snprintf_s(name, sizeof(name), _TRUNCATE, "%s_%04d-%02d-%02d_%02d-%02d-%02d.log",
                baseName.c_str(),
                st.wYear, st.wMonth, st.wDay,
                st.wHour, st.wMinute, st.wSecond);
    return std::string(name);
}
void InitLogger() {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(hOut, &mode)) {
        SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001); // 如果不需要从控制台读取中文，可省略
    Logger::instance().setLogFile(MakeLogFilePath("log").c_str());
    Logger::instance().setLocationMode(LocationDisplayMode::NONE);
    Logger::instance().setLevel(LogLevel::Debug);
    Logger::instance().enableTimestamp(false);
    Logger::instance().setTimestampPrecision(TimestampPrecision::SECONDS);
    Logger::instance().enableTags(true);
    Logger::instance().configureTag("INITIAL", ansi::yellow, ansi::bold);
}
}