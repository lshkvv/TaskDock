#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <string>

enum class RunStatus {
    Ok,
    StartError,
    TimedOut,
    Cancelled,
    OutputLimit
};

struct RunRequest {
    std::wstring application;
    std::wstring command_line;
    std::wstring working_directory;
    std::string stdin_data;
    DWORD timeout_ms = INFINITE;
    std::size_t output_limit = 1024 * 1024;
    bool kill_on_output_limit = false;
    bool install_cancel_handler = false;
};

struct RunResult {
    RunStatus status = RunStatus::StartError;
    DWORD exit_code = 0;
    DWORD win_error = 0;
    DWORD duration_ms = 0;
    std::string stdout_text;
    std::string stderr_text;
};

RunResult run_process(const RunRequest& request);
