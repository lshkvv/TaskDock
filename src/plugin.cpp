#include "plugin.hpp"

#include "util.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

int run_checker(const std::string& dll_path, const std::string& expected, const std::string& actual, std::string& error) {
    if (dll_path.empty()) {
        error = "compare=custom requires checker_dll";
        return -1;
    }
    HMODULE module = LoadLibraryW(utf8_to_wide(dll_path).c_str());
    if (module == nullptr) {
        error = "LoadLibrary failed to open " + dll_path + ", Win32 error " + std::to_string(GetLastError());
        return -1;
    }
    using CheckFn = int (*)(const char*, const char*);
    auto check = reinterpret_cast<CheckFn>(GetProcAddress(module, "check"));
    if (check == nullptr) {
        error = "DLL has no check function";
        FreeLibrary(module);
        return -1;
    }
    int different = check(expected.c_str(), actual.c_str());
    FreeLibrary(module);
    return different == 0 ? 0 : 1;
}
