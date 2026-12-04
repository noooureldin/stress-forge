// Trusted, deliberately simple O(n^2) reference for the maximum-subarray demo.
// For your problem, replace this with a slower but obviously correct solution.
// It must read the same input and print the same answer format as your candidate.
#include <algorithm>
#include <climits>
#include <cstdio>
#include <vector>
int main() {
    int n;
    scanf("%d", &n);
    std::vector<long long> a(n);
    for (auto& x : a) scanf("%lld", &x);
    long long best = LLONG_MIN;
    for (int i = 0; i < n; i++) {
        long long s = 0;
        for (int j = i; j < n; j++) best = std::max(best, s += a[j]);
    }
    printf("%lld\n", best);
}
