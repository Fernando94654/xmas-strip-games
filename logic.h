// Pure game math, no FastLED, so test/test_logic.cpp can check it on a PC.
#pragma once
#include <math.h>

// Position of a light that left `from` at `speed` LEDs/s in direction dir (+1/-1), ms later
inline float lineAt(float from, int dir, float speed, long ms) { return from + dir * speed * ms / 1000.0f; }

// Fold an unbounded distance into a back-and-forth position on 0..len-1
inline float bounce(float x, int len) {
  float period = 2.0f * (len - 1);
  float m = fmodf(x, period);
  if (m < 0) m += period;
  return m <= len - 1 ? m : period - m;
}

// How far the ball still is from the end it is heading to (negative = already past it)
inline float endDist(float pos, int dir, int len) { return dir < 0 ? pos : (len - 1) - pos; }

// Return speed: always a bit faster, more when hit late (close to the end)
inline float returnSpeed(float speed, float d, int zone, float cap) {
  float k = d <= 0 ? 1 : d >= zone ? 0 : 1 - d / zone;
  float s = speed * (1.04f + 0.12f * k);
  return s > cap ? cap : s;
}

// Taps batched by the phone, clamped so an autoclicker can't win
inline int clampTaps(long c, int maxN) { return c < 0 ? 0 : c > maxN ? (int)maxN : (int)c; }
