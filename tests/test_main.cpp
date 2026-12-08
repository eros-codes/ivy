#include <cstdio>
#include <cstring>

#include "TestHarness.h"

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : nullptr;
  int run = 0;
  for (int i = 0; i < th::registryCount(); ++i) {
    const th::TestCase& t = th::registry()[i];
    if (filter && !std::strstr(t.name, filter)) continue;
    th::currentFailed() = false;
    t.fn();
    ++run;
    std::printf("[%s] %s\n", th::currentFailed() ? "FAIL" : " OK ", t.name);
    if (th::currentFailed()) ++th::failures();
  }
  std::printf("\n%d tests, %d failed\n", run, th::failures());
  return th::failures() == 0 ? 0 : 1;
}
