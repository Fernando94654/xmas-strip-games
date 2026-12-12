// g++ -std=c++17 test/test_logic.cpp -o /tmp/t && /tmp/t
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../logic.h"

static bool near(float a, float b) { return fabsf(a - b) < 0.01f; }

int main() {
  assert(near(lineAt(24.5f, -1, 25, 1000), -0.5f));
  assert(near(lineAt(0, 1, 40, 250), 10));

  assert(near(bounce(0, 50), 0));
  assert(near(bounce(49, 50), 49));
  assert(near(bounce(50, 50), 48));   // bounced off the far end
  assert(near(bounce(98, 50), 0));    // back home
  assert(near(bounce(100, 50), 2));   // second lap
  assert(near(bounce(-1, 50), 1));

  assert(near(endDist(3, -1, 50), 3));
  assert(near(endDist(46, 1, 50), 3));
  assert(endDist(50, 1, 50) < 0);

  assert(near(returnSpeed(25, 6, 6, 80), 26));       // early hit: +4%
  assert(near(returnSpeed(25, 0, 6, 80), 29));       // late hit: +16%
  assert(returnSpeed(25, 3, 6, 80) > 26 && returnSpeed(25, 3, 6, 80) < 29);
  assert(near(returnSpeed(79, 0, 6, 80), 80));       // capped

  assert(clampTaps(-5, 3) == 0);
  assert(clampTaps(2, 3) == 2);
  assert(clampTaps(500, 3) == 3);

  puts("ok");
}
