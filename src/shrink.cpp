#include "shrink.hpp"

#include "check.hpp"

#include <optional>
#include <sstream>
#include <vector>

namespace {

struct ArrayCase {
    std::vector<long long> values;
};

std::optional<ArrayCase> parse_array(const std::string& text) {
    std::istringstream in(text);
    int length = 0;
    if (!(in >> length) || length < 0) {
        return std::nullopt;
    }
    ArrayCase parsed;
    parsed.values.resize(static_cast<std::size_t>(length));
    for (int i = 0; i < length; ++i) {
        if (!(in >> parsed.values[static_cast<std::size_t>(i)])) {
            return std::nullopt;
        }
    }
    return parsed;
}

std::string format_array(const ArrayCase& test) {
    std::ostringstream out;
    out << test.values.size() << '\n';
    for (std::size_t i = 0; i < test.values.size(); ++i) {
        if (i != 0) {
            out << ' ';
        }
        out << test.values[i];
    }
    out << '\n';
    return out.str();
}

bool still_wrong(const Suite& suite, const std::string& input) {
    CaseResult result = run_case(suite, input);
    return result.verdict == Verdict::WrongAnswer;
}

}  // namespace

std::string shrink_array(const Suite& suite, const std::string& input, int attempts) {
    auto current = parse_array(input);
    if (!current || attempts <= 0) {
        return input;
    }
    int used = 0;
    std::size_t chunk = current->values.size() / 2;
    while (chunk >= 1 && used < attempts) {
        bool changed = false;
        for (std::size_t i = 0; i < current->values.size() && used < attempts;) {
            if (i + chunk > current->values.size() || current->values.size() - chunk < 1) {
                break;
            }
            ArrayCase trial = *current;
            trial.values.erase(trial.values.begin() + static_cast<std::ptrdiff_t>(i),
                               trial.values.begin() + static_cast<std::ptrdiff_t>(i + chunk));
            ++used;
            if (still_wrong(suite, format_array(trial))) {
                *current = std::move(trial);
                changed = true;
            } else {
                i += chunk;
            }
        }
        if (!changed) {
            chunk /= 2;
        }
    }
    for (std::size_t i = 0; i < current->values.size() && used < attempts; ++i) {
        if (current->values[i] == 0) {
            continue;
        }
        ArrayCase trial = *current;
        trial.values[i] = 0;
        ++used;
        if (still_wrong(suite, format_array(trial))) {
            *current = std::move(trial);
        }
    }
    return format_array(*current);
}
