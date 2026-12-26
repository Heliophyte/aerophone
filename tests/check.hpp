// A test framework small enough to read in one sitting.
#pragma once

#include <cmath>
#include <cstdio>
#include <string>

inline int failures = 0;

inline void check(bool ok, const std::string& what) {
  if (ok) return;
  ++failures;
  std::printf("FAILED  %s\n", what.c_str());
}

inline void checkNear(double got, double want, double tolerance, const std::string& what) {
  char text[96];
  std::snprintf(text, sizeof text, ": got %.6g, want %.6g +- %.3g", got, want, tolerance);
  check(std::abs(got - want) <= tolerance, what + text);
}

inline int report(const char* name) {
  std::printf("%s: %s\n", name, failures == 0 ? "ok" : (std::to_string(failures) + " failure(s)").c_str());
  return failures == 0 ? 0 : 1;
}
