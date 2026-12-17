#include "stress.hpp"

#include "check.hpp"
#include "failure.hpp"
#include "generate.hpp"
#include "shrink.hpp"
#include "util.hpp"

#include <iostream>

namespace {

RunResult run_generator(const Suite& suite, unsigned long long seed, unsigned long long test_case) {
    RunRequest request;
    request.application = utf8_to_wide(suite.generator);
    request.command_line = quote_arg(request.application) + L" --seed " + std::to_wstring(seed) + L" --case " +
                           std::to_wstring(test_case) + L" --size " + std::to_wstring(suite.size);
    if (suite.timeout_ms > 0) {
        request.timeout_ms = static_cast<DWORD>(suite.timeout_ms);
    }
    if (suite.output_limit_bytes > 0) {
        request.output_limit = static_cast<std::size_t>(suite.output_limit_bytes);
    }
    request.kill_on_output_limit = true;
    request.install_cancel_handler = true;
    return run_process(request);
}

}  // namespace

int cmd_stress(const std::string& suite_path, long long count, long long seed_override) {
    Suite suite = load_suite(suite_path);
    if (!suite.error.empty()) {
        std::cerr << suite.error << '\n';
        return 1;
    }
    if (count < 1) {
        count = 1;
    }
    unsigned long long seed = seed_override >= 0 ? static_cast<unsigned long long>(seed_override)
                                                  : static_cast<unsigned long long>(suite.seed);
    int passed = 0;
    for (long long test_case = 1; test_case <= count; ++test_case) {
        std::string input;
        if (suite.builtin) {
            input = generate_builtin(suite, seed, static_cast<unsigned long long>(test_case));
        } else {
            if (suite.generator.empty()) {
                std::cout << "GENERATOR_ERROR\n";
                std::cout << "suite.json has no generator\n";
                return 1;
            }
            RunResult generated = run_generator(suite, seed, static_cast<unsigned long long>(test_case));
            if (generated.status != RunStatus::Ok || generated.exit_code != 0) {
                std::cout << "GENERATOR_ERROR\n";
                std::cout << "case " << test_case << '\n';
                std::cout << generated.stderr_text;
                return 1;
            }
            input = generated.stdout_text;
        }

        CaseResult result = run_case(suite, input);
        if (result.verdict == Verdict::Pass) {
            ++passed;
            if (passed % 10 == 0) {
                std::cout << "[PASS] " << passed << " tests\n";
            }
            continue;
        }

        std::cout << "[FAIL] Case " << test_case << " - " << verdict_name(result.verdict) << '\n';
        print_case_result(result);
        std::string reduced;
        if (suite.builtin && result.verdict == Verdict::WrongAnswer) {
            std::cout << "Reducing counterexample...\n";
            reduced = shrink_array(suite, input, static_cast<int>(suite.shrink_attempts));
        }
        std::string directory = failure_directory(static_cast<unsigned long long>(test_case));
        if (!save_failure(directory, suite, seed, static_cast<unsigned long long>(test_case), input, result, reduced)) {
            std::cerr << "failed to save " << directory << '\n';
        } else {
            std::cout << "Failure saved: " << directory << '\n';
        }
        std::cout << "Summary: " << passed << " PASS before the first FAIL, case " << test_case << '\n';
        std::cout << "Directory: " << directory << '\n';
        return 1;
    }
    std::cout << "[PASS] " << passed << " tests\n";
    std::cout << "Summary: " << passed << " PASS\n";
    return 0;
}
