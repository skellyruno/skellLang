#include "rune_llvm.h"
#include <chrono>
#include <cstdio>
int main() {
  std::string src = "skelly rune 2\n";
  for (int i = 0; i < 30; i++) {
    auto name = "f" + std::to_string(i);
    src += "skell recipe " + name +
           " with x as number yields number\nskell return x";
    for (int k = 0; k < 12; k++)
      src += "+x";
    src += "\nskell end\nreveal " + name + "\n";
  }
  src += "awaken\n";
  auto m = skell::parse_module(src);
  skell::LLVMCache cache;
  auto ref = skell::emit_llvm(m, true, 1, &cache);
  for (bool warm : {false, true}) {
    std::vector<double> times;
    for (int i = 0; i < 101; i++) {
      auto t = std::chrono::steady_clock::now();
      auto ir = skell::emit_llvm(m, true, 4, warm ? &cache : nullptr);
      times.push_back(std::chrono::duration<double, std::micro>(
                          std::chrono::steady_clock::now() - t)
                          .count());
      if (ir != ref)
        return 1;
    }
    std::sort(times.begin(), times.end());
    std::printf("warm=%d median %.2f us\n", int(warm), times[50]);
  }
}
