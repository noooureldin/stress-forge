#include <algorithm>
#include <climits>
#include <cstdio>

// Correct sample solution for the demo: maximum non-empty subarray sum.
// Replace this with a trusted answer only if it remains correct for every legal input.
int main() {
    int n;
    std::scanf("%d", &n);
    long long best = LLONG_MIN, cur = 0;
    for (int i = 0; i < n; i++) {
        long long x;
        std::scanf("%lld", &x);
        cur = std::max(x, cur + x);
        best = std::max(best, cur);
    }
    std::printf("%lld\n", best);
}
