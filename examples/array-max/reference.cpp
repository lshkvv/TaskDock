#include <algorithm>
#include <iostream>
#include <vector>

int main() {
    int n = 0;
    if (!(std::cin >> n) || n < 1) {
        return 1;
    }
    std::vector<long long> values(n);
    for (int i = 0; i < n; ++i) {
        if (!(std::cin >> values[i])) {
            return 1;
        }
    }
    std::cout << *std::max_element(values.begin(), values.end()) << '\n';
    return 0;
}
