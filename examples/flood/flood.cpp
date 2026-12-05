#include <iostream>
#include <string>

int main() {
    std::string block(4096, 'x');
    for (int i = 0; i < 256; ++i) {
        std::cout << block;
    }
    return 0;
}
