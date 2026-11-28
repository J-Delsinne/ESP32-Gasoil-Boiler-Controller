#include <unity.h>

#include "tests.h"

void setUp() {}
void tearDown() {}

int main(int, char**) {
  UNITY_BEGIN();
  run_unit_tests();
  run_controller_tests();
  run_simulation_tests();
  run_safety_tests();
  return UNITY_END();
}
