#pragma once

#include <string>

struct Suite {
    std::string candidate;
    std::string reference;
    std::string generator;
    std::string compare = "exact";
    std::string profile = "random";
    std::string checker_dll;
    long long timeout_ms = 2000;
    long long output_limit_bytes = 1048576;
    long long seed = 1;
    long long size = 8;
    long long length_min = 1;
    long long length_max = 20;
    long long value_min = 0;
    long long value_max = 100;
    long long shrink_attempts = 30;
    bool builtin = false;
    std::string error;
};

Suite load_suite(const std::string& path);
void print_suite(const Suite& suite);
