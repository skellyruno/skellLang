#include "numbers.h"
#include <chrono>
#include <cstdio>
using namespace skell::runtime;
void square(std::int64_t n, double *y, const double *x) {
  for (std::int64_t i = 0; i < n; i++)
    y[i] = x[i] * x[i];
}
int main() {
  WorkerPool pool(4);
  for (int n : {512, 65536, 262144, 1048576}) {
    Numbers x(n), out(n);
    for (int i = 0; i < n; i++)
      x[i] = i;
    std::vector<double> times[2];
    for (int round = 0; round < 61; round++)
      for (int j = 0; j < 2; j++) {
        int mode = (round + j) % 2;
        auto start = std::chrono::steady_clock::now();
        if (mode)
          map_unary(pool, out, x, square);
        else
          square(n, out.data(), x.data());
        auto elapsed = std::chrono::duration<double, std::micro>(
                           std::chrono::steady_clock::now() - start)
                           .count();
        if (round)
          times[mode].push_back(elapsed);
        for (int i = 0; i < n; i++)
          if (out[i] != x[i] * x[i])
            return 1;
      }
    for (auto &v : times)
      std::sort(v.begin(), v.end());
    std::printf("%d serial %.3f pool %.3f us\n", n, times[0][30], times[1][30]);
  }
}
