// ---------- Tug of war (2 players): mash to drag the knot to your end ----------
#define TUG_TAPS_PER_LED 2
const uint8_t TG_READY = 1, TG_PLAY = 2;

float tugPos;

void tugStart() {
  tugPos = (STRIP_LEDS - 1) / 2.0f;
  setPhase(TG_READY);
}

void tugRun(uint32_t t, uint32_t) {
  clearStrip();
  float mid = (STRIP_LEDS - 1) / 2.0f;
  int k = lroundf(tugPos);
  gl[0] = ZONE_COL[0];
  gl[STRIP_LEDS - 1] = ZONE_COL[1];
  if (phase == TG_READY) {  // three blinks, then go
    if ((t % 500) < 250 && t < 1500) fill_solid(gl, STRIP_LEDS, CRGB(60, 60, 60));
    if (t > 1800) setPhase(TG_PLAY);
  }
  // ground gained since the start, in the leader's color
  for (int i = 0; i < STRIP_LEDS; i++)
    if ((i >= tugPos && i <= mid) || (i <= tugPos && i >= mid)) gl[i] = ZONE_COL[tugPos < mid ? 0 : 1].scale8(120);
  gl[k] = CRGB::White;
  v[0] = k;
}

void tugPress(uint8_t s, int c) {
  if (phase != TG_PLAY || s > 1) return;
  tugPos += (s == 0 ? -1 : 1) * clampTaps(c, 3) / (float)TUG_TAPS_PER_LED;
  if (tugPos <= 0) gameOver(0, 0);
  else if (tugPos >= STRIP_LEDS - 1) gameOver(1, 0);
}
