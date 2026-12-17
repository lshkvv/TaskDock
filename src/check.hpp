#pragma once

#include "process/process_runner.hpp"
#include "suite.hpp"

#include <string>

enum class Verdict {
    Pass,
    WrongAnswer,
    Timeout,
    OutputLimit,
    NonZeroExit,
    StartError,
    GeneratorError,
    ReferenceError,
    CheckerError,
    Cancelled
};

struct CaseResult {
    Verdict verdict = Verdict::StartError;
    std::string expected;
    std::string actual;
    std::string detail;
    RunResult reference_run;
    RunResult candidate_run;
};

CaseResult run_case(const Suite& suite, const std::string& input);
const char* verdict_name(Verdict verdict);
void print_case_result(const CaseResult& result);
int cmd_once(const std::string& suite_path, const std::string& input_path);
