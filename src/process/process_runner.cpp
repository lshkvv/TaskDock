#include "process_runner.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {

void close_handle(HANDLE& handle) {
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
        CloseHandle(handle);
        handle = nullptr;
    }
}

std::string read_pipe(HANDLE pipe) {
    std::string data;
    char buffer[4096];
    DWORD read = 0;
    while (ReadFile(pipe, buffer, sizeof(buffer), &read, nullptr) && read > 0) {
        data.append(buffer, buffer + read);
    }
    return data;
}

}  // namespace

RunResult run_process(const RunRequest& request) {
    RunResult result;
    SECURITY_ATTRIBUTES inherit{};
    inherit.nLength = sizeof(inherit);
    inherit.bInheritHandle = TRUE;

    HANDLE stdin_read = nullptr;
    HANDLE stdin_write = nullptr;
    HANDLE stdout_read = nullptr;
    HANDLE stdout_write = nullptr;
    HANDLE stderr_read = nullptr;
    HANDLE stderr_write = nullptr;
    HANDLE process = nullptr;
    HANDLE thread = nullptr;

    if (!CreatePipe(&stdin_read, &stdin_write, &inherit, 0) ||
        !CreatePipe(&stdout_read, &stdout_write, &inherit, 0) ||
        !CreatePipe(&stderr_read, &stderr_write, &inherit, 0)) {
        result.win_error = GetLastError();
        close_handle(stdin_read);
        close_handle(stdin_write);
        close_handle(stdout_read);
        close_handle(stdout_write);
        close_handle(stderr_read);
        close_handle(stderr_write);
        return result;
    }

    // Родительские концы ребёнку не нужны. Пока наследуется всё, что помечено inheritable.
    SetHandleInformation(stdin_write, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stdout_read, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stderr_read, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = stdin_read;
    startup.hStdOutput = stdout_write;
    startup.hStdError = stderr_write;

    PROCESS_INFORMATION info{};
    std::wstring command = request.command_line.empty() ? request.application : request.command_line;
    BOOL created = CreateProcessW(
        request.application.empty() ? nullptr : request.application.c_str(),
        command.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        request.working_directory.empty() ? nullptr : request.working_directory.c_str(),
        &startup,
        &info);

    close_handle(stdin_read);
    close_handle(stdout_write);
    close_handle(stderr_write);
    if (!created) {
        result.win_error = GetLastError();
        close_handle(stdin_write);
        close_handle(stdout_read);
        close_handle(stderr_read);
        return result;
    }
    process = info.hProcess;
    thread = info.hThread;

    const char* cursor = request.stdin_data.data();
    DWORD left = static_cast<DWORD>(request.stdin_data.size());
    while (left > 0) {
        DWORD written = 0;
        if (!WriteFile(stdin_write, cursor, left, &written, nullptr) || written == 0) {
            break;
        }
        cursor += written;
        left -= written;
    }
    close_handle(stdin_write);

    // Короткий ответ помещается в буфер канала, поэтому процесс успевает завершиться.
    // Большой stdout здесь ещё может остановить и ребёнка, и ожидание.
    ULONGLONG started = GetTickCount64();
    WaitForSingleObject(process, INFINITE);
    result.stdout_text = read_pipe(stdout_read);
    result.stderr_text = read_pipe(stderr_read);
    GetExitCodeProcess(process, &result.exit_code);
    result.duration_ms = static_cast<DWORD>(GetTickCount64() - started);
    result.status = RunStatus::Ok;

    close_handle(stdout_read);
    close_handle(stderr_read);
    close_handle(thread);
    close_handle(process);
    return result;
}
