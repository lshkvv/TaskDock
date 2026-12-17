#pragma once

#include <string>

// 0 — answers match, 1 — they differ, -1 — the checker could not be loaded or called.
int run_checker(const std::string& dll_path, const std::string& expected, const std::string& actual, std::string& error);
