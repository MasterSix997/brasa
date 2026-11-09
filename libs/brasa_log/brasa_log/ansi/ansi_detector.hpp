#pragma once

#include <cstdlib>
#include <cstring>
#include <stdio.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif

inline bool stdout_is_tty()
{
#ifdef _WIN32
    return _isatty(_fileno(stdout));
#else
    return isatty(STDOUT_FILENO);
#endif
}

inline bool enable_ansi_windows()
{
#ifdef _WIN32
    HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);

    DWORD mode;
    if (!GetConsoleMode(handle, &mode))
        return false;

    mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;

    return SetConsoleMode(handle, mode);
#else
    return true;
#endif
}

inline bool env_is_set(const char* name)
{
#ifdef _WIN32
    char* value = nullptr;
    size_t len = 0;
    if (_dupenv_s(&value, &len, name) != 0 || !value)
        return false;
    std::free(value);
    return true;
#else
    return std::getenv(name) != nullptr;
#endif
}

inline bool supports_ansi()
{
    if (env_is_set("NO_COLOR"))
        return false;

    if (!stdout_is_tty())
        return false;

#ifndef _WIN32
    const char* term = std::getenv("TERM");
    if (!term || std::strcmp(term, "dumb") == 0)
        return false;

    return true;
#else
    return enable_ansi_windows();
#endif
}
