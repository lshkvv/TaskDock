#include "regression.hpp"

#include "failure.hpp"

#include <filesystem>
#include <iostream>

int cmd_regression(const std::string& root) {
    namespace fs = std::filesystem;
    if (!fs::exists(root)) {
        std::cerr << "нет каталога " << root << '\n';
        return 1;
    }
    int ran = 0;
    int failed = 0;
    for (const auto& entry : fs::directory_iterator(root)) {
        if (!entry.is_directory()) {
            continue;
        }
        const fs::path dir = entry.path();
        if (!fs::exists(dir / "original.in") || !fs::exists(dir / "metadata.json")) {
            continue;
        }
        ++ran;
        std::cout << dir.filename().string() << '\n';
        if (cmd_replay(dir.string()) != 0) {
            ++failed;
        }
    }
    std::cout << "regression: " << ran << " tests, " << failed << " failed\n";
    if (ran == 0) {
        return 1;
    }
    return failed == 0 ? 0 : 1;
}
