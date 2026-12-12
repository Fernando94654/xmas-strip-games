// ---------- Stopper (1 player): stop the bouncing light inside the gold zone ----------
const uint8_t ST_PLAY = 1, ST_HIT = 2;

int stZone, stWidth;
float stSpeed;

void stopperLevel() {
  stWidth = max(1, 8 - v[0]);
  stZone = random16(0, STRIP_LEDS - stWidth + 1);
  stSpeed = min(70, 15 + v[0] * 4);
  setPhase(ST_PLAY);
}

void stopperStart() { stopperLevel(); }

int stopperPos(uint32_t t) { return lroundf(bounce(stSpeed * t / 1000.0f, STRIP_LEDS)); }

void stopperRun(uint32_t t, uint32_t) {
  clearStrip();
  fill_solid(gl + stZone, stWidth, ZONE_COL[2].scale8(90));
  if (phase == ST_PLAY) {
    gl[stopperPos(t)] = CRGB::White;
  } else {  // ST_HIT: green sparkle, next level
    for (int i = 0; i < 8; i++) gl[random16(STRIP_LEDS)] = CRGB(120, 255, 120);
    if (t > 700) stopperLevel();
  }
  v[1] = stWidth;
}

void stopperPress(uint8_t, int) {
  if (phase != ST_PLAY) return;
  uint32_t t = millis() - phaseStart;
  int p = stopperPos(t > LAG_MS ? t - LAG_MS : 0);
  if (p >= stZone && p < stZone + stWidth) { v[0]++; setPhase(ST_HIT); }
  else gameOver(-1, v[0]);
}
