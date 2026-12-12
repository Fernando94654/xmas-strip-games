// ---------- Ping Pong (2 players): P1 hits at LED 0, P2 at the last LED ----------
#define HIT_ZONE (STRIP_LEDS / 6)        // LEDs at each end where a hit counts
#define LATE_LEDS 3.0f                   // still a hit this far past the end
#define MISS_WAIT_MS (LAG_MS + 80)       // a tap may still be on its way: wait this long before calling a miss
#define PONG_START (STRIP_LEDS / 2.0f)   // LEDs/s on each serve: ~2 s end to end
#define PONG_MAX (STRIP_LEDS * 1.6f)
#define PONG_WIN 5
const uint8_t PG_SERVE = 1, PG_PLAY = 2, PG_POINT = 3;

float pFrom, pSpeed;
int8_t pDir;
uint32_t pT0, pLock[2];
int16_t pBestRally;

float pongPos(uint32_t now) { return lineAt(pFrom, pDir, pSpeed, (long)(now - pT0)); }

// Ball position `lag` ms ago (never before the last hit)
float pongAgo(uint32_t now, uint32_t lag) { return pongPos(now - lag < pT0 ? pT0 : now - lag); }

void pongStart() {
  pDir = random8(2) ? 1 : -1;
  pBestRally = 0;
  setPhase(PG_SERVE);
}

void pongZones() {
  for (int i = 0; i < HIT_ZONE; i++) {
    gl[i] = ZONE_COL[0].scale8(40);
    gl[STRIP_LEDS - 1 - i] = ZONE_COL[1].scale8(40);
  }
}

void pongRun(uint32_t t, uint32_t now) {
  clearStrip();
  switch (phase) {
    case PG_SERVE:  // show the score, ball blinks in the middle
      drawScores(v[0], v[1]);
      if ((t % 400) < 200) gl[STRIP_LEDS / 2] = CRGB::White;
      if (t > 1500) {
        pFrom = (STRIP_LEDS - 1) / 2.0f;
        pSpeed = PONG_START;
        pT0 = now;
        v[2] = 0;
        pLock[0] = pLock[1] = 0;
        setPhase(PG_PLAY);
      }
      break;
    case PG_PLAY: {
      pongZones();
      float p = pongPos(now);
      for (int k = 0; k < 3; k++) {  // ball with a short tail
        int i = lroundf(p) - pDir * k;
        if (i >= 0 && i < STRIP_LEDS) gl[i] = CRGB(255, 255, 255).scale8(255 >> (k * 2));
      }
      if (endDist(pongAgo(now, MISS_WAIT_MS), pDir, STRIP_LEDS) < -LATE_LEDS) {  // missed
        uint8_t scorer = pDir < 0 ? 1 : 0;
        v[scorer]++;
        if (v[scorer] >= PONG_WIN) { gameOver(scorer, pBestRally); break; }
        setPhase(PG_POINT);  // next serve goes toward whoever missed: pDir stays
      }
      break;
    }
    case PG_POINT: {  // scorer's half blinks
      uint8_t scorer = pDir < 0 ? 1 : 0;
      if ((t % 300) < 150) {
        int a = scorer ? STRIP_LEDS / 2 : 0;
        fill_solid(gl + a, STRIP_LEDS / 2, ZONE_COL[scorer]);
      }
      if (t > 900) setPhase(PG_SERVE);
      break;
    }
  }
}

void pongPress(uint8_t s, int) {
  uint32_t now = millis();
  if (phase != PG_PLAY || s > 1 || now < pLock[s]) return;
  int8_t myDir = s == 0 ? -1 : 1;  // direction the ball travels toward this player
  float jp = pongAgo(now, LAG_MS);
  float d = endDist(jp, myDir, STRIP_LEDS);
  if (pDir != myDir || d > HIT_ZONE - 0.5f || d < -LATE_LEDS) {  // whiff: short lockout stops mashing
    pLock[s] = now + 250;
    return;
  }
  pSpeed = returnSpeed(pSpeed, d, HIT_ZONE, PONG_MAX);
  pFrom = constrain(jp, 0.0f, STRIP_LEDS - 1.0f);
  pT0 = now - LAG_MS < pT0 ? pT0 : now - LAG_MS;
  pDir = -pDir;
  v[2]++;
  if (v[2] > pBestRally) pBestRally = v[2];
}
