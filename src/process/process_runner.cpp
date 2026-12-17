#include "process_runner.hpp"

#include "handle.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <cstring>
#include <memory>
#include <string>

namespace {

std::atomic<HANDLE> g_job{nullptr};
std::atomic<HANDLE> g_cancel_event{nullptr};

BOOL WINAPI on_console_cancel(DWORD event) {
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) {
        return FALSE;
    }
    HANDLE cancel = g_cancel_event.load();
    if (cancel != nullptr) {
        SetEvent(cancel);
    }
    HANDLE job = g_job.load();
    if (job != nullptr) {
        TerminateJobObject(job, 1);
    }
    return TRUE;
}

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
    std::size_t limit = 0;
    bool pending = false;
    bool eof = false;
    bool hit_limit = false;

    bool arm() {
        if (eof || pending) {
            return !eof;
        }
        std::memset(&overlapped, 0, sizeof(overlapped));
        overlapped.hEvent = event.get();
        ResetEvent(event.get());
        DWORD read = 0;
        if (ReadFile(pipe.get(), buffer, sizeof(buffer), &read, &overlapped)) {
            // The event is signaled too. finish_pending takes the bytes so they are not appended twice.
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

    bool finish_pending() {
        DWORD read = 0;
        if (!GetOverlappedResult(pipe.get(), &overlapped, &read, FALSE)) {
            eof = true;
            pending = false;
            return false;
        }
        pending = false;
        take(read);
        return !hit_limit;
    }

    void take(DWORD read) {
        std::size_t room = limit > data.size() ? limit - data.size() : 0;
        std::size_t copy = read;
        if (copy > room) {
            copy = room;
            hit_limit = true;
        }
        data.append(buffer, buffer + copy);
        if (read > copy) {
            hit_limit = true;
        }
    }
};

bool create_async_read_pipe(Handle& read_end, Handle& write_end, DWORD& error) {
    static volatile LONG counter = 0;
    LONG id = InterlockedIncrement(&counter);
    std::wstring name = L"\\\\.\\pipe\\taskdock-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(id);
    SECURITY_ATTRIBUTES inherit{};
    inherit.nLength = sizeof(inherit);
    inherit.bInheritHandle = TRUE;

    // CreatePipe cannot set FILE_FLAG_OVERLAPPED, so the read end is a named pipe.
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

void stop_job(HANDLE job) {
    if (job != nullptr) {
        TerminateJobObject(job, 1);
    }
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
        EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED,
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

    // Wall-clock limit for the run. Job memory is left unlimited on purpose:
    // JOB_OBJECT_LIMIT_PROCESS_MEMORY and JOB_OBJECT_LIMIT_JOB_MEMORY are different counters.
    Handle job(CreateJobObjectW(nullptr, nullptr));
    if (!job) {
        result.win_error = GetLastError();
        TerminateProcess(process.get(), 1);
        return result;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)) ||
        !AssignProcessToJobObject(job.get(), process.get())) {
        result.win_error = GetLastError();
        TerminateProcess(process.get(), 1);
        return result;
    }
    if (ResumeThread(thread.get()) == static_cast<DWORD>(-1)) {
        result.win_error = GetLastError();
        stop_job(job.get());
        return result;
    }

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
    out_reader.event.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    err_reader.event.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    out_reader.limit = request.output_limit;
    err_reader.limit = request.output_limit;
    if (!out_reader.event || !err_reader.event) {
        result.win_error = GetLastError();
        stop_job(job.get());
        return result;
    }

    Handle cancel_event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    bool handler_set = false;
    if (request.install_cancel_handler && cancel_event) {
        g_job.store(job.get());
        g_cancel_event.store(cancel_event.get());
        handler_set = SetConsoleCtrlHandler(on_console_cancel, TRUE) == TRUE;
    }

    ULONGLONG started = GetTickCount64();
    out_reader.arm();
    err_reader.arm();
    bool running = true;
    while (running || out_reader.pending || err_reader.pending) {
        HANDLE waits[4];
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
        if (handler_set) {
            waits[count++] = cancel_event.get();
        }
        if (count == 0) {
            break;
        }

        DWORD slice = INFINITE;
        if (request.timeout_ms != INFINITE) {
            ULONGLONG passed = GetTickCount64() - started;
            if (passed >= request.timeout_ms) {
                result.status = RunStatus::TimedOut;
                stop_job(job.get());
                running = false;
                break;
            }
            slice = static_cast<DWORD>(request.timeout_ms - passed);
        }

        DWORD wait = WaitForMultipleObjects(count, waits, FALSE, slice);
        if (wait == WAIT_TIMEOUT) {
            result.status = RunStatus::TimedOut;
            stop_job(job.get());
            running = false;
            break;
        }
        if (wait == WAIT_FAILED) {
            result.win_error = GetLastError();
            stop_job(job.get());
            running = false;
            break;
        }

        DWORD index = wait - WAIT_OBJECT_0;
        HANDLE signaled = waits[index];
        if (handler_set && signaled == cancel_event.get()) {
            result.status = RunStatus::Cancelled;
            stop_job(job.get());
            running = false;
            break;
        }
        if (running && signaled == process.get()) {
            running = false;
            GetExitCodeProcess(process.get(), &result.exit_code);
        } else if (out_reader.pending && signaled == out_reader.event.get()) {
            out_reader.finish_pending();
            if (!out_reader.hit_limit) {
                out_reader.arm();
            }
        } else if (err_reader.pending && signaled == err_reader.event.get()) {
            err_reader.finish_pending();
            if (!err_reader.hit_limit) {
                err_reader.arm();
            }
        }

        if (request.kill_on_output_limit && (out_reader.hit_limit || err_reader.hit_limit)) {
            result.status = RunStatus::OutputLimit;
            stop_job(job.get());
            running = false;
            break;
        }
    }

    auto cancel_pending = [](PipeReader& reader) {
        if (!reader.pending || !reader.pipe) {
            return;
        }
        CancelIoEx(reader.pipe.get(), &reader.overlapped);
        DWORD read = 0;
        GetOverlappedResult(reader.pipe.get(), &reader.overlapped, &read, TRUE);
        reader.pending = false;
    };
    if (result.status == RunStatus::StartError && result.win_error == 0) {
        result.status = RunStatus::Ok;
    }
    cancel_pending(out_reader);
    cancel_pending(err_reader);
    if (result.status == RunStatus::TimedOut || result.status == RunStatus::OutputLimit || result.status == RunStatus::Cancelled) {
        WaitForSingleObject(process.get(), 2000);
        GetExitCodeProcess(process.get(), &result.exit_code);
    } else if (result.exit_code == STILL_ACTIVE) {
        GetExitCodeProcess(process.get(), &result.exit_code);
    }

    result.stdout_text = std::move(out_reader.data);
    result.stderr_text = std::move(err_reader.data);
    result.duration_ms = static_cast<DWORD>(GetTickCount64() - started);

    if (handler_set) {
        g_cancel_event.store(nullptr);
        g_job.store(nullptr);
        SetConsoleCtrlHandler(on_console_cancel, FALSE);
    }
    return result;
}
