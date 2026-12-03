#include "process_runner.hpp"

#include "handle.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <memory>
#include <string>

namespace {

struct AttributeList {
    std::unique_ptr<char[]> storage;
    LPPROC_THREAD_ATTRIBUTE_LIST list = nullptr;

    ~AttributeList() {
        if (list != nullptr) {
            DeleteProcThreadAttributeList(list);
        }
    }
};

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

    HANDLE raw_stdin_read = nullptr;
    HANDLE raw_stdin_write = nullptr;
    HANDLE raw_stdout_read = nullptr;
    HANDLE raw_stdout_write = nullptr;
    HANDLE raw_stderr_read = nullptr;
    HANDLE raw_stderr_write = nullptr;
    if (!CreatePipe(&raw_stdin_read, &raw_stdin_write, &inherit, 0) ||
        !CreatePipe(&raw_stdout_read, &raw_stdout_write, &inherit, 0) ||
        !CreatePipe(&raw_stderr_read, &raw_stderr_write, &inherit, 0)) {
        result.win_error = GetLastError();
        return result;
    }

    Handle stdin_read(raw_stdin_read);
    Handle stdin_write(raw_stdin_write);
    Handle stdout_read(raw_stdout_read);
    Handle stdout_write(raw_stdout_write);
    Handle stderr_read(raw_stderr_read);
    Handle stderr_write(raw_stderr_write);

    SetHandleInformation(stdin_write.get(), HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stdout_read.get(), HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stderr_read.get(), HANDLE_FLAG_INHERIT, 0);

    HANDLE inherited[3] = {stdin_read.get(), stdout_write.get(), stderr_write.get()};
    SIZE_T attribute_bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_bytes);
    AttributeList attributes;
    attributes.storage = std::make_unique<char[]>(attribute_bytes);
    attributes.list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.storage.get());
    if (!InitializeProcThreadAttributeList(attributes.list, 1, 0, &attribute_bytes)) {
        result.win_error = GetLastError();
        return result;
    }
    if (!UpdateProcThreadAttribute(
            attributes.list,
            0,
            PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            inherited,
            sizeof(inherited),
            nullptr,
            nullptr)) {
        result.win_error = GetLastError();
        return result;
    }

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = stdin_read.get();
    startup.StartupInfo.hStdOutput = stdout_write.get();
    startup.StartupInfo.hStdError = stderr_write.get();
    startup.lpAttributeList = attributes.list;

    std::wstring command = request.command_line.empty() ? request.application : request.command_line;
    PROCESS_INFORMATION info{};
    BOOL created = CreateProcessW(
        request.application.empty() ? nullptr : request.application.c_str(),
        command.data(),
        nullptr,
        nullptr,
        TRUE,
        EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW,
        nullptr,
        request.working_directory.empty() ? nullptr : request.working_directory.c_str(),
        &startup.StartupInfo,
        &info);
    if (!created) {
        result.win_error = GetLastError();
        return result;
    }
    Handle process(info.hProcess);
    Handle thread(info.hThread);
    stdin_read.reset();
    stdout_write.reset();
    stderr_write.reset();

    const char* cursor = request.stdin_data.data();
    DWORD left = static_cast<DWORD>(request.stdin_data.size());
    while (left > 0) {
        DWORD written = 0;
        if (!WriteFile(stdin_write.get(), cursor, left, &written, nullptr) || written == 0) {
            break;
        }
        cursor += written;
        left -= written;
    }
    stdin_write.reset();

    ULONGLONG started = GetTickCount64();
    WaitForSingleObject(process.get(), INFINITE);
    result.stdout_text = read_pipe(stdout_read.get());
    result.stderr_text = read_pipe(stderr_read.get());
    GetExitCodeProcess(process.get(), &result.exit_code);
    result.duration_ms = static_cast<DWORD>(GetTickCount64() - started);
    result.status = RunStatus::Ok;
    return result;
}
