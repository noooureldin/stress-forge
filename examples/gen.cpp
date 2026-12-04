// Demo generator: n is in [1,8], values are in [-5,5], and argv[1] is the seed.
// For your problem, change these rules so every generated test follows its constraints.
// Keep the output format exactly as your solution and brute-force program expect.
#include <cstdio>
#include <random>
#include <string>
int main(int, char** argv) {
    std::mt19937 rng(std::stoi(argv[1]));
    int n = rng() % 8 + 1;
    printf("%d\n", n);
    for (int i = 0; i < n; i++) printf("%d ", (int)(rng() % 11) - 5);
    puts("");
}
