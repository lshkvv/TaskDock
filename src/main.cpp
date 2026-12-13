#include "check.hpp"
#include "failure.hpp"
#include "regression.hpp"
#include "stress.hpp"
#include "suite.hpp"
#include "util.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <iostream>
#include <string>
#include <vector>

namespace {

std::vector<std::wstring> command_args() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> args;
    for (int i = 0; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    LocalFree(argv);
    return args;
}

std::wstring option(const std::vector<std::wstring>& args, const std::wstring& name) {
    for (std::size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == name) {
            return args[i + 1];
        }
    }
    return {};
}

void usage() {
    std::cout << "taskdock run <exe> [--input file] [--timeout ms] [--output-limit bytes]\n";
    std::cout << "taskdock suite <suite.json>\n";
    std::cout << "taskdock once <suite.json> --input <file>\n";
    std::cout << "taskdock stress <suite.json> [--count n] [--seed n]\n";
    std::cout << "taskdock replay <failures/case-n>\n";
    std::cout << "taskdock regression <каталог>\n";
}

int cmd_run(const std::vector<std::wstring>& args) {
    if (args.size() < 3) {
        usage();
        return 2;
    }
    RunRequest request;
    request.application = args[2];
    request.command_line = quote_arg(args[2]);
    std::wstring input_path = option(args, L"--input");
    std::wstring timeout = option(args, L"--timeout");
    std::wstring limit = option(args, L"--output-limit");
    if (!timeout.empty()) {
        request.timeout_ms = static_cast<DWORD>(std::stoul(timeout));
    }
    if (!limit.empty()) {
        request.output_limit = static_cast<std::size_t>(std::stoull(limit));
        request.kill_on_output_limit = true;
    }
    request.install_cancel_handler = true;
    if (!input_path.empty()) {
        std::string error;
        request.stdin_data = read_text_file(wide_to_utf8(input_path), error);
        if (!error.empty()) {
            std::cerr << error << '\n';
            return 1;
        }
    }
    RunResult result = run_process(request);
    if (result.status == RunStatus::StartError) {
        std::cerr << "START_ERROR " << result.win_error << '\n';
        return 1;
    }
    std::cout << result.stdout_text;
    if (!result.stderr_text.empty()) {
        std::cerr << result.stderr_text;
    }
    if (result.status == RunStatus::TimedOut) {
        std::cerr << "TIMEOUT\n";
        return 1;
    }
    if (result.status == RunStatus::OutputLimit) {
        std::cerr << "OUTPUT_LIMIT\n";
        return 1;
    }
    if (result.status == RunStatus::Cancelled) {
        std::cerr << "CANCELLED\n";
        return 1;
    }
    return result.exit_code == 0 ? 0 : 1;
}

}  // namespace

int main() {
    std::vector<std::wstring> args = command_args();
    if (args.size() < 2) {
        usage();
        return 2;
    }
    const std::wstring& command = args[1];
    if (command == L"run") {
        return cmd_run(args);
    }
    if (command == L"suite" && args.size() >= 3) {
        Suite suite = load_suite(wide_to_utf8(args[2]));
        if (!suite.error.empty()) {
            std::cerr << suite.error << '\n';
            return 1;
        }
        print_suite(suite);
        return 0;
    }
    if (command == L"once" && args.size() >= 3) {
        std::wstring input = option(args, L"--input");
        if (input.empty()) {
            usage();
            return 2;
        }
        return cmd_once(wide_to_utf8(args[2]), wide_to_utf8(input));
    }
    if (command == L"stress" && args.size() >= 3) {
        long long count = 10;
        long long seed = -1;
        if (!option(args, L"--count").empty()) {
            count = std::stoll(option(args, L"--count"));
        }
        if (!option(args, L"--seed").empty()) {
            seed = std::stoll(option(args, L"--seed"));
        }
        return cmd_stress(wide_to_utf8(args[2]), count, seed);
    }
    if (command == L"replay" && args.size() >= 3) {
        return cmd_replay(wide_to_utf8(args[2]));
    }
    if (command == L"regression" && args.size() >= 3) {
        return cmd_regression(wide_to_utf8(args[2]));
    }
    usage();
    return 2;
}
