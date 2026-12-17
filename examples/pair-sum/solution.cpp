// Intentionally wrong solution used to demonstrate TaskDock.
// The inner loop stops at n - 1, so a pair whose right element is last is missed.
// On cases/ok.in both answers match. On cases/fail.in the reference prints 3 and this solution prints 2.
#include <iostream>
#include <vector>

int main() {
    int n = 0;
    int s = 0;
    if (!(std::cin >> n >> s)) {
        return 1;
    }
    std::vector<int> a(n);
    for (int i = 0; i < n; ++i) {
        if (!(std::cin >> a[i])) {
            return 1;
        }
    }

    long long answer = 0;
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n - 1; ++j) {
            if (a[i] + a[j] == s) {
                ++answer;
            }
        }
    }
    std::cout << answer << '\n';
    return 0;
}
