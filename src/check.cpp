#include "check.hpp"

#include "plugin.hpp"
#include "util.hpp"

#include <iostream>

namespace {

RunRequest make_request(const std::string& exe, const std::string& input, const Suite& suite) {
    RunRequest request;
    request.application = utf8_to_wide(exe);
    request.command_line = quote_arg(request.application);
    request.stdin_data = input;
    if (suite.timeout_ms > 0) {
        request.timeout_ms = static_cast<DWORD>(suite.timeout_ms);
    }
    if (suite.output_limit_bytes > 0) {
        request.output_limit = static_cast<std::size_t>(suite.output_limit_bytes);
    }
    request.kill_on_output_limit = true;
    request.install_cancel_handler = true;
    return request;
}

Verdict status_verdict(RunStatus status) {
    if (status == RunStatus::TimedOut) {
        return Verdict::Timeout;
    }
    if (status == RunStatus::OutputLimit) {
        return Verdict::OutputLimit;
    }
    if (status == RunStatus::Cancelled) {
        return Verdict::Cancelled;
    }
    if (status == RunStatus::StartError) {
        return Verdict::StartError;
    }
    return Verdict::Pass;
}

}  // namespace

const char* verdict_name(Verdict verdict) {
    switch (verdict) {
    case Verdict::Pass: return "PASS";
    case Verdict::WrongAnswer: return "WRONG_ANSWER";
    case Verdict::Timeout: return "TIMEOUT";
    case Verdict::OutputLimit: return "OUTPUT_LIMIT";
    case Verdict::NonZeroExit: return "NONZERO_EXIT";
    case Verdict::StartError: return "START_ERROR";
    case Verdict::GeneratorError: return "GENERATOR_ERROR";
    case Verdict::ReferenceError: return "REFERENCE_ERROR";
    case Verdict::CheckerError: return "CHECKER_ERROR";
    case Verdict::Cancelled: return "CANCELLED";
    }
    return "START_ERROR";
}

void print_case_result(const CaseResult& result) {
    std::cout << verdict_name(result.verdict) << '\n';
    if (!result.detail.empty()) {
        std::cout << result.detail << '\n';
    }
    if (result.verdict == Verdict::WrongAnswer) {
        std::cout << "Expected: " << result.expected;
        if (result.expected.empty() || result.expected.back() != '\n') {
            std::cout << '\n';
        }
        std::cout << "Actual: " << result.actual;
        if (result.actual.empty() || result.actual.back() != '\n') {
            std::cout << '\n';
        }
    }
}

CaseResult run_case(const Suite& suite, const std::string& input) {
    CaseResult result;
    if (suite.candidate.empty()) {
        result.verdict = Verdict::StartError;
        result.detail = "в настройках нет candidate";
        return result;
    }
    if (suite.compare == "survive") {
        result.candidate_run = run_process(make_request(suite.candidate, input, suite));
        result.actual = result.candidate_run.stdout_text;
        const Verdict candidate_status = status_verdict(result.candidate_run.status);
        if (candidate_status == Verdict::StartError) {
            result.verdict = Verdict::StartError;
            result.detail = "не удалось запустить решение, код Win32 " + std::to_string(result.candidate_run.win_error);
            return result;
        }
        if (candidate_status != Verdict::Pass) {
            result.verdict = candidate_status;
            return result;
        }
        if (result.candidate_run.exit_code != 0) {
            result.verdict = Verdict::NonZeroExit;
            result.detail = "решение завершилось с кодом " + std::to_string(result.candidate_run.exit_code);
            return result;
        }
        result.verdict = Verdict::Pass;
        return result;
    }
    if (suite.reference.empty()) {
        result.verdict = Verdict::StartError;
        result.detail = "в настройках нет reference";
        return result;
    }

    result.reference_run = run_process(make_request(suite.reference, input, suite));
    result.candidate_run = run_process(make_request(suite.candidate, input, suite));

    Verdict reference_status = status_verdict(result.reference_run.status);
    Verdict candidate_status = status_verdict(result.candidate_run.status);
    if (reference_status == Verdict::StartError) {
        result.verdict = Verdict::ReferenceError;
        result.detail = "не удалось запустить эталон, код Win32 " + std::to_string(result.reference_run.win_error);
        return result;
    }
    if (candidate_status == Verdict::StartError) {
        result.verdict = Verdict::StartError;
        result.detail = "не удалось запустить решение, код Win32 " + std::to_string(result.candidate_run.win_error);
        return result;
    }
    if (reference_status != Verdict::Pass) {
        result.verdict = reference_status;
        return result;
    }
    if (candidate_status != Verdict::Pass) {
        result.verdict = candidate_status;
        return result;
    }
    if (result.reference_run.exit_code != 0) {
        result.verdict = Verdict::ReferenceError;
        result.detail = "эталон завершился с кодом " + std::to_string(result.reference_run.exit_code);
        return result;
    }
    if (result.candidate_run.exit_code != 0) {
        result.verdict = Verdict::NonZeroExit;
        result.detail = "решение завершилось с кодом " + std::to_string(result.candidate_run.exit_code);
        return result;
    }

    result.expected = result.reference_run.stdout_text;
    result.actual = result.candidate_run.stdout_text;
    if (suite.compare == "custom") {
        int checker = run_checker(suite.checker_dll, result.expected, result.actual, result.detail);
        if (checker < 0) {
            result.verdict = Verdict::CheckerError;
        } else if (checker == 0) {
            result.verdict = Verdict::Pass;
        } else {
            result.verdict = Verdict::WrongAnswer;
        }
        return result;
    }
    result.verdict = result.expected == result.actual ? Verdict::Pass : Verdict::WrongAnswer;
    return result;
}

int cmd_once(const std::string& suite_path, const std::string& input_path) {
    Suite suite = load_suite(suite_path);
    if (!suite.error.empty()) {
        std::cerr << suite.error << '\n';
        return 1;
    }
    std::string error;
    std::string input = read_text_file(input_path, error);
    if (!error.empty()) {
        std::cerr << error << '\n';
        return 1;
    }
    CaseResult result = run_case(suite, input);
    print_case_result(result);
    return result.verdict == Verdict::Pass ? 0 : 1;
}
