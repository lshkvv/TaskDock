#include "suite.hpp"

#include "util.hpp"

#include <iostream>

namespace {

template <typename T>
void assign_number(const std::string& text, const char* key, T& field) {
    if (auto value = json_number(text, key)) {
        field = static_cast<T>(*value);
    }
}

}  // namespace

Suite load_suite(const std::string& path) {
    Suite suite;
    std::string error;
    std::string text = read_text_file(path, error);
    if (!error.empty()) {
        suite.error = error;
        return suite;
    }
    if (auto value = json_string(text, "candidate")) {
        suite.candidate = *value;
    }
    if (auto value = json_string(text, "reference")) {
        suite.reference = *value;
    }
    if (auto value = json_string(text, "generator")) {
        suite.generator = *value;
    }
    if (auto value = json_string(text, "compare")) {
        suite.compare = *value;
    }
    if (auto value = json_string(text, "profile")) {
        suite.profile = *value;
    }
    if (auto value = json_string(text, "checker_dll")) {
        suite.checker_dll = *value;
    }
    assign_number(text, "timeout_ms", suite.timeout_ms);
    assign_number(text, "output_limit_bytes", suite.output_limit_bytes);
    assign_number(text, "seed", suite.seed);
    assign_number(text, "size", suite.size);
    assign_number(text, "length_min", suite.length_min);
    assign_number(text, "length_max", suite.length_max);
    assign_number(text, "value_min", suite.value_min);
    assign_number(text, "value_max", suite.value_max);
    assign_number(text, "shrink_attempts", suite.shrink_attempts);
    if (auto colon = json_key_pos(text, "builtin"); colon != std::string_view::npos) {
        std::string_view rest = std::string_view(text).substr(colon + 1, 16);
        suite.builtin = rest.find("true") != std::string_view::npos;
    }
    const bool survive = suite.compare == "survive";
    if (suite.candidate.empty() || (!survive && suite.reference.empty())) {
        suite.error = survive ? "suite.json needs a candidate"
                              : "suite.json needs a candidate and a reference";
    }
    return suite;
}

void print_suite(const Suite& suite) {
    if (!suite.error.empty()) {
        std::cerr << suite.error << '\n';
        return;
    }
    std::cout << "candidate: " << suite.candidate << '\n';
    std::cout << "reference: " << suite.reference << '\n';
    std::cout << "generator: " << suite.generator << '\n';
    std::cout << "compare: " << suite.compare << '\n';
    std::cout << "timeout_ms: " << suite.timeout_ms << '\n';
    std::cout << "output_limit_bytes: " << suite.output_limit_bytes << '\n';
    std::cout << "seed: " << suite.seed << '\n';
    std::cout << "size: " << suite.size << '\n';
    std::cout << "builtin: " << (suite.builtin ? "true" : "false") << '\n';
    std::cout << "profile: " << suite.profile << '\n';
    std::cout << "checker_dll: " << suite.checker_dll << '\n';
}
