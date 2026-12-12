#pragma once

#include "suite.hpp"

#include <cstdint>
#include <string>

std::string generate_builtin(const Suite& suite, std::uint64_t seed, std::uint64_t test_case);
