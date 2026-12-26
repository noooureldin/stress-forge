#include <algorithm>
#include <climits>
#include <cstdio>

// Correct sample solution for the demo: maximum non-empty subarray sum.
// Replace this with a trusted answer only if it remains correct for every legal input.
int main() {
    int n;
    if (std::scanf("%d", &n) != 1 || n <= 0) {
        std::fprintf(stderr, "expected a positive array length\n");
        return 1;
    }
    long long best = LLONG_MIN, cur = 0;
    for (int i = 0; i < n; i++) {
        long long x;
        if (std::scanf("%lld", &x) != 1) {
            std::fprintf(stderr, "expected %d array values\n", n);
            return 1;
        }
        cur = std::max(x, cur + x);
        best = std::max(best, cur);
    }
    std::printf("%lld\n", best);
}
