#include <algorithm>
#include <cstdio>

// Intentionally wrong demo: best starts at 0, so all-negative arrays return 0.
// The stress tester should find and shrink this bug.
// For another problem, replace this candidate and adapt brute.cpp and gen.cpp too.
// All programs must use the same input format; the brute program must be correct.
int main() {
    int n;
    std::scanf("%d", &n);

    long long best = 0;
    long long current = 0;

    for (int i = 0; i < n; ++i) {
        long long value;
        std::scanf("%lld", &value);
        current = std::max(value, current + value);
        best = std::max(best, current);
    }

    std::printf("%lld\n", best);
}
