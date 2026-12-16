#pragma once

#include <string>

// 0 — ответы совпали, 1 — различаются, -1 — проверку не удалось загрузить или вызвать.
int run_checker(const std::string& dll_path, const std::string& expected, const std::string& actual, std::string& error);
