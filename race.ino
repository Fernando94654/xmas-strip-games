// ---------- Race (2-4 players): mash to move your dot to the end ----------
#define RACE_TAPS_PER_LED 2
const uint8_t RC_READY = 1, RC_PLAY = 2;

uint16_t rcTaps[4];

void raceStart() {
  memset(rcTaps, 0, sizeof(rcTaps));
  setPhase(RC_READY);
}

void raceRun(uint32_t t, uint32_t) {
  clearStrip();
  gl[STRIP_LEDS - 1] = CRGB::White;  // finish line
  if (phase == RC_READY) {
    if ((t % 500) < 250 && t < 1500) fill_solid(gl, STRIP_LEDS, CRGB(60, 60, 60));
    if (t > 1800) setPhase(RC_PLAY);
  }
  for (int i = 0; i < nPlayers; i++) {
    v[i] = rcTaps[i] / RACE_TAPS_PER_LED;
    gl[v[i]] = ZONE_COL[i];
  }
}

void racePress(uint8_t s, int c) {
  if (phase != RC_PLAY) return;
  rcTaps[s] += clampTaps(c, 3);
  if (rcTaps[s] / RACE_TAPS_PER_LED >= STRIP_LEDS - 1) gameOver(s, 0);
}
