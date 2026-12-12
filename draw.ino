// ---------- Quick draw (2 players): first tap after the strip turns green wins ----------
const uint8_t DR_READY = 1, DR_WAIT = 2, DR_GO = 3, DR_RESULT = 4;

uint32_t drGoAt;
int8_t drWinner;
bool drFalse;
int16_t drBest;

void drawStart() {
  drBest = 0;
  v[3] = 1;
  setPhase(DR_READY);
}

void drawRound(uint8_t winner, bool falseStart, int16_t ms) {
  drWinner = winner;
  drFalse = falseStart;
  v[winner]++;
  v[2] = ms;
  if (ms > 0 && (drBest == 0 || ms < drBest)) drBest = ms;
  setPhase(DR_RESULT);
}

void drawRun(uint32_t t, uint32_t now) {
  clearStrip();
  switch (phase) {
    case DR_READY:  // show the score between rounds
      drawScores(v[0], v[1]);
      if (t > 1500) { drGoAt = now + random16(2000, 6000); setPhase(DR_WAIT); }
      break;
    case DR_WAIT:
      fill_solid(gl, STRIP_LEDS, CRGB(40, 0, 0));
      if (now >= drGoAt) setPhase(DR_GO);
      break;
    case DR_GO:
      fill_solid(gl, STRIP_LEDS, CRGB::Green);
      if (t > 5000) setPhase(DR_READY);  // nobody fired: replay the round
      break;
    case DR_RESULT: {  // winner's half lights up; a false start blinks white on the loser's half
      int half = STRIP_LEDS / 2;
      fill_solid(gl + (drWinner ? half : 0), half, ZONE_COL[drWinner]);
      if (drFalse && (t % 300) < 150) fill_solid(gl + (drWinner ? 0 : half), half, CRGB(80, 80, 80));
      if (t > 1800) {
        if (v[drWinner] >= 2) gameOver(drWinner, drBest);
        else { v[3]++; setPhase(DR_READY); }
      }
      break;
    }
  }
}

void drawPress(uint8_t s, int) {
  if (s > 1) return;
  if (phase == DR_WAIT) drawRound(1 - s, true, 0);
  else if (phase == DR_GO) drawRound(s, false, min<uint32_t>(millis() - phaseStart, 9999));
}
