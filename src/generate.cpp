#include "generate.hpp"

#include <algorithm>
#include <sstream>
#include <vector>

namespace {

class Lcg {
public:
    explicit Lcg(std::uint64_t state) : state_(state == 0 ? 1 : state) {}

    std::uint64_t next() {
        state_ = state_ * 6364136223846793005ull + 1;
        return state_;
    }

    long long uniform(long long lo, long long hi) {
        if (hi < lo) {
            hi = lo;
        }
        return lo + static_cast<long long>(next() % static_cast<std::uint64_t>(hi - lo + 1));
    }

private:
    std::uint64_t state_;
};

std::string format_array(const std::vector<long long>& values) {
    std::ostringstream out;
    out << values.size() << '\n';
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i != 0) {
            out << ' ';
        }
        out << values[i];
    }
    out << '\n';
    return out.str();
}

}  // namespace

std::string generate_builtin(const Suite& suite, std::uint64_t seed, std::uint64_t test_case) {
    Lcg rng(seed * 1000003ull + test_case);
    int length = static_cast<int>(rng.uniform(suite.length_min, suite.length_max));
    if (suite.profile == "minimal") {
        length = static_cast<int>(suite.length_min);
    }
    if (length < 1) {
        length = 1;
    }
    std::vector<long long> values(static_cast<std::size_t>(length));
    auto fill_random = [&]() {
        for (long long& value : values) {
            value = rng.uniform(suite.value_min, suite.value_max);
        }
    };

    if (suite.profile == "same") {
        long long value = rng.uniform(suite.value_min, suite.value_max);
        std::fill(values.begin(), values.end(), value);
    } else if (suite.profile == "increasing") {
        fill_random();
        std::sort(values.begin(), values.end());
    } else if (suite.profile == "decreasing") {
        fill_random();
        std::sort(values.begin(), values.end(), std::greater<long long>());
    } else if (suite.profile == "duplicates") {
        long long pool[3] = {
            rng.uniform(suite.value_min, suite.value_max),
            rng.uniform(suite.value_min, suite.value_max),
            rng.uniform(suite.value_min, suite.value_max),
        };
        for (long long& value : values) {
            value = pool[rng.uniform(0, 2)];
        }
    } else if (suite.profile == "boundary") {
        for (std::size_t i = 0; i < values.size(); ++i) {
            values[i] = (i % 2 == 0) ? suite.value_min : suite.value_max;
        }
        if (values.size() >= 2 && test_case % 2 == 0 && suite.value_max != suite.value_min) {
            for (std::size_t i = 0; i + 1 < values.size(); ++i) {
                values[i] = suite.value_min;
            }
            values.back() = suite.value_max;
        }
    } else {
        fill_random();
    }
    return format_array(values);
}
