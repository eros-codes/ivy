// Minimal dependency-free test harness (no GoogleTest download needed).
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace th {

constexpr int kMaxTests = 1024;

struct TestCase {
  const char* name;
  void (*fn)();
};

inline TestCase* registry() {
  static TestCase cases[kMaxTests];
  return cases;
}
inline int& registryCount() {
  static int n = 0;
  return n;
}
inline int& failures() {
  static int f = 0;
  return f;
}
inline bool& currentFailed() {
  static bool b = false;
  return b;
}

struct Registrar {
  Registrar(const char* name, void (*fn)()) {
    if (registryCount() >= kMaxTests) {  // (it used to overflow silently at 256)
      std::fprintf(stderr, "too many tests: raise th::kMaxTests\n");
      std::abort();
    }
    registry()[registryCount()++] = TestCase{name, fn};
  }
};

inline void fail(const char* file, int line, const char* expr) {
  std::printf("    FAIL %s:%d  %s\n", file, line, expr);
  currentFailed() = true;
}

}  // namespace th

#define TEST(name)                                         \
  static void name();                                      \
  static th::Registrar registrar_##name(#name, &name);     \
  static void name()

#define CHECK(cond)                                  \
  do {                                               \
    if (!(cond)) {                                   \
      th::fail(__FILE__, __LINE__, #cond);           \
      return;                                        \
    }                                                \
  } while (0)

#define CHECK_NEAR(a, b, tol) CHECK(std::fabs((a) - (b)) <= (tol))
