// Demo validator: accept n in [1,8], followed by exactly n values in [-5,5].
// Update these limits to match the legal inputs for your problem.
#include <iostream>
#include <string>

int main() {
    int count = 0;
    if (!(std::cin >> count) || count < 1 || count > 8) {
        return 1;
    }

    for (int i = 0; i < count; ++i) {
        int value = 0;
        if (!(std::cin >> value) || value < -5 || value > 5) {
            return 1;
        }
    }

    std::string extra_input;
    if (std::cin >> extra_input) {
        return 1;
    }
    return 0;
}
