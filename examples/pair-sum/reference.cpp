// Reference: the number of unordered pairs i < j with a[i] + a[j] == s.
// A slow scan of every pair. It is trustworthy on short inputs.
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
        for (int j = i + 1; j < n; ++j) {
            if (a[i] + a[j] == s) {
                ++answer;
            }
        }
    }
    std::cout << answer << '\n';
    return 0;
}
