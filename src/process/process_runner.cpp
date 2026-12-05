#include "process_runner.hpp"

#include "handle.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstring>
#include <limits>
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

struct PipeReader {
    Handle pipe;
    Handle event;
    OVERLAPPED overlapped{};
    char buffer[4096]{};
    std::string data;
    bool pending = false;
    bool eof = false;

    bool arm() {
        if (eof || pending) {
            return !eof;
        }
        std::memset(&overlapped, 0, sizeof(overlapped));
        overlapped.hEvent = event.get();
        ResetEvent(event.get());
        DWORD read = 0;
        if (ReadFile(pipe.get(), buffer, sizeof(buffer), &read, &overlapped)) {
            pending = true;
            return true;
        }
        if (GetLastError() == ERROR_IO_PENDING) {
            pending = true;
            return true;
        }
        eof = true;
        pending = false;
        return false;
    }

    void finish_pending() {
        DWORD read = 0;
        if (!GetOverlappedResult(pipe.get(), &overlapped, &read, FALSE)) {
            eof = true;
            pending = false;
            return;
        }
        pending = false;
        data.append(buffer, buffer + read);
        arm();
    }
};

bool create_async_read_pipe(Handle& read_end, Handle& write_end, DWORD& error) {
    static volatile LONG counter = 0;
    LONG id = InterlockedIncrement(&counter);
    std::wstring name = L"\\\\.\\pipe\\taskdock-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(id);
    SECURITY_ATTRIBUTES inherit{};
    inherit.nLength = sizeof(inherit);
    inherit.bInheritHandle = TRUE;
    // CreatePipe не умеет FILE_FLAG_OVERLAPPED, поэтому читающий конец — отдельный канал.
    HANDLE reader = CreateNamedPipeW(
        name.c_str(),
        PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
        1,
        64 * 1024,
        64 * 1024,
        0,
        &inherit);
    if (reader == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        return false;
    }
    HANDLE writer = CreateFileW(name.c_str(), GENERIC_WRITE, 0, &inherit, OPEN_EXISTING, 0, nullptr);
    if (writer == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        CloseHandle(reader);
        return false;
    }
    read_end.reset(reader);
    write_end.reset(writer);
    SetHandleInformation(read_end.get(), HANDLE_FLAG_INHERIT, 0);
    return true;
}

void cancel_pending(PipeReader& reader) {
    if (!reader.pending || !reader.pipe) {
        return;
    }
    CancelIoEx(reader.pipe.get(), &reader.overlapped);
    DWORD read = 0;
    GetOverlappedResult(reader.pipe.get(), &reader.overlapped, &read, TRUE);
    reader.pending = false;
}

}  // namespace

RunResult run_process(const RunRequest& request) {
    RunResult result;
    DWORD pipe_error = 0;
    SECURITY_ATTRIBUTES inherit{};
    inherit.nLength = sizeof(inherit);
    inherit.bInheritHandle = TRUE;

    HANDLE raw_stdin_read = nullptr;
    HANDLE raw_stdin_write = nullptr;
    if (!CreatePipe(&raw_stdin_read, &raw_stdin_write, &inherit, 0)) {
        result.win_error = GetLastError();
        return result;
    }
    Handle stdin_read(raw_stdin_read);
    Handle stdin_write(raw_stdin_write);
    SetHandleInformation(stdin_write.get(), HANDLE_FLAG_INHERIT, 0);

    Handle stdout_read;
    Handle stdout_write;
    Handle stderr_read;
    Handle stderr_write;
    if (!create_async_read_pipe(stdout_read, stdout_write, pipe_error) ||
        !create_async_read_pipe(stderr_read, stderr_write, pipe_error)) {
        result.win_error = pipe_error;
        return result;
    }

    HANDLE inherited[3] = {stdin_read.get(), stdout_write.get(), stderr_write.get()};
    SIZE_T attribute_bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_bytes);
    AttributeList attributes;
    attributes.storage = std::make_unique<char[]>(attribute_bytes);
    attributes.list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.storage.get());
    if (!InitializeProcThreadAttributeList(attributes.list, 1, 0, &attribute_bytes) ||
        !UpdateProcThreadAttribute(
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

    PipeReader out_reader;
    PipeReader err_reader;
    out_reader.pipe = std::move(stdout_read);
    err_reader.pipe = std::move(stderr_read);
    out_reader.event.reset(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    err_reader.event.reset(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    if (!out_reader.event || !err_reader.event) {
        result.win_error = GetLastError();
        TerminateProcess(process.get(), 1);
        return result;
    }

    ULONGLONG started = GetTickCount64();
    out_reader.arm();
    err_reader.arm();
    bool running = true;
    while (running || out_reader.pending || err_reader.pending) {
        HANDLE waits[3];
        int count = 0;
        if (running) {
            waits[count++] = process.get();
        }
        if (out_reader.pending) {
            waits[count++] = out_reader.event.get();
        }
        if (err_reader.pending) {
            waits[count++] = err_reader.event.get();
        }
        if (count == 0) {
            break;
        }
        DWORD wait = WaitForMultipleObjects(count, waits, FALSE, INFINITE);
        if (wait == WAIT_FAILED) {
            result.win_error = GetLastError();
            TerminateProcess(process.get(), 1);
            break;
        }
        HANDLE signaled = waits[wait - WAIT_OBJECT_0];
        if (running && signaled == process.get()) {
            running = false;
            GetExitCodeProcess(process.get(), &result.exit_code);
        } else if (out_reader.pending && signaled == out_reader.event.get()) {
            out_reader.finish_pending();
        } else if (err_reader.pending && signaled == err_reader.event.get()) {
            err_reader.finish_pending();
        }
    }
    cancel_pending(out_reader);
    cancel_pending(err_reader);
    if (result.win_error == 0) {
        result.status = RunStatus::Ok;
    }
    result.stdout_text = std::move(out_reader.data);
    result.stderr_text = std::move(err_reader.data);
    result.duration_ms = static_cast<DWORD>(GetTickCount64() - started);
    (void)std::numeric_limits<std::size_t>::max();
    return result;
}
