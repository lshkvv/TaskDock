#include <cstring>

extern "C" __declspec(dllexport) int check(const char* expected, const char* actual) {
    if (expected == nullptr || actual == nullptr) {
        return 1;
    }
    return std::strcmp(expected, actual) == 0 ? 0 : 1;
}
