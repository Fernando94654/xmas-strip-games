// ---------- Simon (1 player): repeat the color sequence ----------
const uint8_t SI_READY = 1, SI_SHOW = 2, SI_INPUT = 3, SI_OK = 4;
const int ZONE_LEN = STRIP_LEDS / 4;
const uint8_t MAX_SEQ = 100;

uint8_t seq[MAX_SEQ];
uint8_t seqLen = 0, inputPos = 0;
int8_t flashZone = -1;
uint32_t flashUntil = 0;

void drawZone(int z, uint8_t level) {
  CRGB c = ZONE_COL[z];
  c.nscale8(level);
  for (int i = z * ZONE_LEN + 1; i < (z + 1) * ZONE_LEN - 1; i++) gl[i] = c;
}

void drawBase(uint8_t level) {
  clearStrip();
  for (int z = 0; z < 4; z++) drawZone(z, level);
}

void simonStart() {
  seqLen = 1;
  seq[0] = random8(4);
  inputPos = 0;
  setPhase(SI_READY);
}

void simonRun(uint32_t t, uint32_t now) {
  v[0] = seqLen;
  v[1] = inputPos;
  switch (phase) {
    case SI_READY:  // three blinks of all zones
      drawBase((t % 500) < 250 && t < 1500 ? 255 : 30);
      if (t > 1800) setPhase(SI_SHOW);
      break;
    case SI_SHOW: {  // play the sequence, faster each round
      uint32_t on = max(220, 600 - seqLen * 25), step = on + on / 3;
      uint32_t idx = t / step;
      drawBase(30);
      if (idx >= seqLen) { inputPos = 0; setPhase(SI_INPUT); }
      else if (t % step < on) drawZone(seq[idx], 255);
      break;
    }
    case SI_INPUT:
      drawBase(30);
      if (flashZone >= 0 && now < flashUntil) drawZone(flashZone, 255);
      if (t > INPUT_TIMEOUT) gameOver(-1, seqLen - 1);
      break;
    case SI_OK:  // round cleared: quick green sparkle
      drawBase(30);
      for (int i = 0; i < 8; i++) gl[random16(STRIP_LEDS)] = CRGB(120, 255, 120);
      if (t > 800) {
        if (seqLen >= MAX_SEQ) { gameOver(-1, seqLen); break; }
        seq[seqLen++] = random8(4);
        setPhase(SI_SHOW);
      }
      break;
  }
}

void simonPress(uint8_t, int c) {
  if (phase != SI_INPUT || c < 0 || c > 3) return;
  flashZone = c;
  flashUntil = millis() + 250;
  if (c == seq[inputPos]) {
    inputPos++;
    phaseStart = millis();  // reset the input timeout
    if (inputPos >= seqLen) setPhase(SI_OK);
  } else {
    gameOver(-1, seqLen - 1);
  }
}
