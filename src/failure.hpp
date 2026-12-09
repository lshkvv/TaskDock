#pragma once

#include "check.hpp"
#include "suite.hpp"

#include <cstdint>
#include <string>

std::string failure_directory(std::uint64_t test_case);

bool save_failure(const std::string& directory,
                  const Suite& suite,
                  std::uint64_t seed,
                  std::uint64_t test_case,
                  const std::string& input,
                  const CaseResult& result,
                  const std::string& reduced);

int cmd_replay(const std::string& directory);
