#include "failure.hpp"

#include "util.hpp"

#include <filesystem>
#include <sstream>

std::string failure_directory(std::uint64_t test_case) {
    return "failures/case-" + std::to_string(test_case);
}

bool save_failure(const std::string& directory,
                  const Suite& suite,
                  std::uint64_t seed,
                  std::uint64_t test_case,
                  const std::string& input,
                  const CaseResult& result,
                  const std::string& reduced) {
    std::error_code mkdir_error;
    std::filesystem::create_directories(directory, mkdir_error);
    if (mkdir_error) {
        return false;
    }
    std::string error;
    if (!write_text_file(directory + "/original.in", input, error)) {
        return false;
    }
    if (!write_text_file(directory + "/expected.out", result.expected, error)) {
        return false;
    }
    if (!write_text_file(directory + "/actual.out", result.actual, error)) {
        return false;
    }
    if (!write_text_file(directory + "/candidate.stderr", result.candidate_run.stderr_text, error)) {
        return false;
    }
    if (!write_text_file(directory + "/reference.stderr", result.reference_run.stderr_text, error)) {
        return false;
    }
    if (!reduced.empty() && !write_text_file(directory + "/reduced.in", reduced, error)) {
        return false;
    }

    std::ostringstream meta;
    meta << "{\n";
    meta << "  \"seed\": " << seed << ",\n";
    meta << "  \"case\": " << test_case << ",\n";
    meta << "  \"candidate\": \"" << suite.candidate << "\",\n";
    meta << "  \"reference\": \"" << suite.reference << "\",\n";
    meta << "  \"compare\": \"" << suite.compare << "\",\n";
    meta << "  \"timeout_ms\": " << suite.timeout_ms << ",\n";
    meta << "  \"output_limit_bytes\": " << suite.output_limit_bytes << ",\n";
    meta << "  \"candidate_exit\": " << result.candidate_run.exit_code << ",\n";
    meta << "  \"reference_exit\": " << result.reference_run.exit_code << ",\n";
    meta << "  \"duration_ms\": " << (result.candidate_run.duration_ms + result.reference_run.duration_ms) << ",\n";
    meta << "  \"verdict\": \"" << verdict_name(result.verdict) << "\"\n";
    meta << "}\n";
    return write_text_file(directory + "/metadata.json", meta.str(), error);
}

