#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <FastLED.h>

#define DATA_PIN 16
#define NUM_LEDS 120       // whole strip for the Christmas effects
#define STRIP_LEDS 50      // LEDs used for the game zones
#define MAX_MA 850         // stay under the 1 A supply
#define SHOW_MS 30000      // time per idle effect
#define INPUT_TIMEOUT 10000

const char *AP_SSID = "Christmas-Simon";

CRGB leds[NUM_LEDS];
CRGB prev[NUM_LEDS];
WebServer server(80);
DNSServer dns;
Preferences prefs;

// ---------- Idle Christmas show ----------
uint8_t effect = 0;
uint32_t effectStart = 0;

void bulbs(uint32_t t) {
  static const CRGB cols[] = {CRGB::Red, CRGB(255, 120, 0), CRGB::Green, CRGB::Blue, CRGB(255, 180, 40)};
  for (int i = 0; i < NUM_LEDS; i++) {
    CRGB c = cols[i % 5];
    c.nscale8(160 + scale8(sin8(t / 6 + i * 37), 95));
    leds[i] = c;
  }
}

void candyCane(uint32_t t) {
  int off = t / 60;
  for (int i = 0; i < NUM_LEDS; i++) leds[i] = ((i + off) / 5) % 2 ? CRGB::Red : CRGB(255, 220, 200);
}

void twinkle(uint32_t) {
  for (int i = 0; i < NUM_LEDS; i++) leds[i] = blend(leds[i], CRGB(0, 18, 4), 18);
  if (random8() < 90) leds[random16(NUM_LEDS)] = random8() < 200 ? CRGB(255, 200, 120) : CRGB::Red;
}

void snow(uint32_t t) {
  static uint32_t last = 0;
  if (t - last < 45 && t > last) return;
  last = t;
  for (int i = NUM_LEDS - 1; i > 0; i--) leds[i] = leds[i - 1];
  leds[0] = random8() < 40 ? CRGB(200, 220, 255) : CRGB(0, 0, 10);
}

void comets(uint32_t t) {
  fadeToBlackBy(leds, NUM_LEDS, 40);
  int p = (t / 18) % NUM_LEDS;
  leds[p] = CRGB::Red;
  leds[(p + NUM_LEDS / 2) % NUM_LEDS] = CRGB::Green;
  if (random8() < 30) leds[random16(NUM_LEDS)] += CRGB(255, 200, 80);
}

void sleigh(uint32_t) {
  fadeToBlackBy(leds, NUM_LEDS, 25);
  int p = beatsin16(12, 0, NUM_LEDS - 1);
  for (int k = -2; k <= 2; k++) if (p + k >= 0 && p + k < NUM_LEDS) leds[p + k] = CRGB(255, 170, 30);
  if (random8() < 120) leds[random16(NUM_LEDS)] += CRGB(120, 120, 120);
}

void fireplace(uint32_t) {
  static uint8_t heat[NUM_LEDS];
  for (int i = 0; i < NUM_LEDS; i++) {
    heat[i] = qsub8(heat[i], random8(0, 12));
    if (random8() < 25) heat[i] = qadd8(heat[i], random8(120, 255));
    leds[i] = HeatColor(scale8(heat[i], 200) + 30);
  }
}

typedef void (*Effect)(uint32_t);
Effect effects[] = {bulbs, candyCane, twinkle, comets, snow, sleigh, fireplace};
const uint8_t N_EFFECTS = sizeof(effects) / sizeof(effects[0]);

// Start the next effect with a crossfade from whatever is on the strip
void nextEffect(uint32_t now) {
  memcpy(prev, leds, sizeof(leds));
  effect = (effect + 1) % N_EFFECTS;
  effectStart = now;
  fill_solid(leds, NUM_LEDS, CRGB::Black);
}

void runShow(uint32_t now) {
  uint32_t t = now - effectStart;
  if (t > SHOW_MS) { nextEffect(now); t = 0; }
  effects[effect](t);
  if (t < 1500) {
    static CRGB keep[NUM_LEDS];
    memcpy(keep, leds, sizeof(leds));
    uint8_t a = t * 255 / 1500;
    for (int i = 0; i < NUM_LEDS; i++) leds[i] = blend(prev[i], keep[i], a);
    FastLED.show();
    memcpy(leds, keep, sizeof(leds));
  } else {
    FastLED.show();
  }
}

// ---------- Simon game ----------
enum Phase { P_IDLE, P_READY, P_SHOW, P_INPUT, P_OK, P_FAIL, P_RECORD };
const CRGB ZONE_COL[4] = {CRGB::Red, CRGB::Green, CRGB(255, 150, 0), CRGB::Blue};
const int ZONE_LEN = STRIP_LEDS / 4;
const uint8_t MAX_SEQ = 100;

uint8_t seq[MAX_SEQ];
uint8_t seqLen = 0, inputPos = 0;
Phase phase = P_IDLE;
uint32_t phaseStart = 0;
uint32_t token = 0;
uint16_t best = 0, lastScore = 0;
int8_t flashZone = -1;
uint32_t flashUntil = 0;

void setPhase(uint8_t p) { phase = (Phase)p; phaseStart = millis(); }

void drawZone(int z, uint8_t level) {
  CRGB c = ZONE_COL[z];
  c.nscale8(level);
  for (int i = z * ZONE_LEN + 1; i < (z + 1) * ZONE_LEN - 1; i++) leds[i] = c;
}

void drawBase(uint8_t level) {
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  for (int z = 0; z < 4; z++) drawZone(z, level);
}

void startGame() {
  token = esp_random() % 900000000 + 1;
  seqLen = 1;
  seq[0] = random8(4);
  lastScore = 0;
  setPhase(P_READY);
}

void endGame() {
  lastScore = seqLen - 1;
  if (lastScore > best) {
    best = lastScore;
    prefs.putUShort("best", best);
    setPhase(P_RECORD);
  } else {
    setPhase(P_FAIL);
  }
}

void goIdle() {
  token = 0;
  phase = P_IDLE;
  nextEffect(millis());
}

void runGame(uint32_t now) {
  uint32_t t = now - phaseStart;
  switch (phase) {
    case P_READY:  // three blinks of all zones
      drawBase((t % 500) < 250 && t < 1500 ? 255 : 30);
      if (t > 1800) setPhase(P_SHOW);
      break;
    case P_SHOW: {  // play the sequence, faster each round
      uint32_t on = max(220, 600 - seqLen * 25), step = on + on / 3;
      uint32_t idx = t / step;
      drawBase(30);
      if (idx >= seqLen) { inputPos = 0; setPhase(P_INPUT); }
      else if (t % step < on) drawZone(seq[idx], 255);
      break;
    }
    case P_INPUT:
      drawBase(30);
      if (flashZone >= 0 && now < flashUntil) drawZone(flashZone, 255);
      if (t > INPUT_TIMEOUT) endGame();
      break;
    case P_OK:  // round cleared: quick green sparkle
      drawBase(30);
      for (int i = 0; i < 8; i++) leds[random16(STRIP_LEDS)] = CRGB(120, 255, 120);
      if (t > 800) {
        if (seqLen >= MAX_SEQ) { endGame(); break; }
        seq[seqLen++] = random8(4);
        setPhase(P_SHOW);
      }
      break;
    case P_FAIL:  // red blinks, then score as gold LEDs
      fill_solid(leds, NUM_LEDS, CRGB::Black);
      if (t < 1500) { if ((t % 500) < 250) fill_solid(leds, STRIP_LEDS, CRGB::Red); }
      else for (int i = 0; i < lastScore && i < STRIP_LEDS; i++) leds[i] = CRGB(255, 170, 30);
      if (t > 4500) goIdle();
      break;
    case P_RECORD:  // new record: rainbow with fireworks
      fill_rainbow(leds, STRIP_LEDS, t / 4, 7);
      for (int i = 0; i < 6; i++) leds[random16(STRIP_LEDS)] = CRGB::White;
      if (t > 5000) goIdle();
      break;
    default: break;
  }
  FastLED.show();
}

// ---------- Web ----------
const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Christmas Simon</title>
<style>
body{margin:0;font-family:system-ui,sans-serif;background:#0b3d2a;color:#fff;text-align:center;padding:16px;box-sizing:border-box}
h1{margin:6px 0 2px;font-size:30px}
#msg{font-size:19px;min-height:2.8em;margin:8px auto;max-width:420px}
#grid{display:grid;grid-template-columns:1fr 1fr;gap:14px;width:min(88vw,400px);margin:0 auto}
.b{aspect-ratio:1;border:0;border-radius:24px;opacity:.35;transition:opacity .15s,transform .08s;touch-action:manipulation}
.b.on{opacity:1}.b.hit{transform:scale(.9);filter:brightness(1.7)}
#go{margin-top:18px;font-size:22px;padding:14px 44px;border:0;border-radius:40px;background:#fff;color:#0b3d2a;font-weight:700}
#go:disabled{opacity:.35}
#sc{margin-top:12px;color:#cfe3d8}
</style></head><body>
<h1>Christmas Simon</h1>
<div id="msg">Connecting...</div>
<div id="grid">
<button class="b" data-c="0" style="background:#e02424" aria-label="red"></button>
<button class="b" data-c="1" style="background:#1fb35a" aria-label="green"></button>
<button class="b" data-c="2" style="background:#ffa21a" aria-label="gold"></button>
<button class="b" data-c="3" style="background:#2f6bff" aria-label="blue"></button>
</div>
<button id="go">Start</button>
<div id="sc"></div>
<script>
{
let k=0,played=false,ac=null;
const $=id=>document.getElementById(id),btns=[...document.querySelectorAll('.b')],F=[330,392,494,587];
function beep(c){try{ac=ac||new(window.AudioContext||window.webkitAudioContext)();const o=ac.createOscillator(),g=ac.createGain();o.frequency.value=F[c]||660;o.connect(g);g.connect(ac.destination);g.gain.setValueAtTime(.25,ac.currentTime);g.gain.exponentialRampToValueAtTime(.001,ac.currentTime+.3);o.start();o.stop(ac.currentTime+.3)}catch(e){}}
async function j(u){const r=await fetch(u,{cache:'no-store'});return r.json()}
function render(s){
  const p=s.p,mine=s.mine;let m;
  if(p==0)m=played?'Game over! You scored '+s.last+'. Play again?':'Press Start, watch the strip, then repeat the colors here.';
  else if(!mine)m='Someone is playing. Watch the strip!';
  else m=['','Get ready...','Watch the strip...','Your turn! '+s.pos+' / '+s.len,'Nice! Next round...','Game over! You scored '+s.last,'New record: '+s.last+'!'][p];
  $('msg').textContent=m;
  const act=mine&&p==3;btns.forEach(b=>b.classList.toggle('on',act));
  $('go').disabled=p!=0;
  $('sc').textContent='Round '+(p==0?'-':s.len)+'  |  Lab record '+s.b;
}
async function poll(){try{render(await j('/state?k='+k))}catch(e){$('msg').textContent='Reconnecting...'}setTimeout(poll,250)}
btns.forEach(b=>b.addEventListener('pointerdown',e=>{
  if(!b.classList.contains('on'))return;
  e.preventDefault();const c=+b.dataset.c;beep(c);
  b.classList.add('hit');setTimeout(()=>b.classList.remove('hit'),150);
  fetch('/press?k='+k+'&c='+c,{cache:'no-store'}).catch(()=>{});
}));
$('go').addEventListener('click',async()=>{
  beep(4);
  try{const r=await j('/start');if(r.k){k=r.k;played=true}}catch(e){}
});
poll();
}
</script></body></html>)HTML";

uint32_t argToken() { return strtoul(server.arg("k").c_str(), nullptr, 10); }

void sendJson(int code, const char *body) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", body);
}

void hState() {
  char buf[160];
  bool mine = token && argToken() == token;
  snprintf(buf, sizeof(buf), "{\"p\":%d,\"mine\":%s,\"len\":%u,\"pos\":%u,\"last\":%u,\"b\":%u}",
           phase, mine ? "true" : "false", seqLen, inputPos, lastScore, best);
  sendJson(200, buf);
}

void hStart() {
  if (phase != P_IDLE) { sendJson(409, "{\"busy\":1}"); return; }
  startGame();
  char buf[40];
  snprintf(buf, sizeof(buf), "{\"k\":%lu}", (unsigned long)token);
  sendJson(200, buf);
}

void hPress() {
  if (phase != P_INPUT || argToken() != token) { sendJson(409, "{\"ok\":0}"); return; }
  int c = server.arg("c").toInt();
  if (c < 0 || c > 3) { sendJson(400, "{\"ok\":0}"); return; }
  flashZone = c;
  flashUntil = millis() + 250;
  if (c == seq[inputPos]) {
    inputPos++;
    phaseStart = millis();  // reset the input timeout
    if (inputPos >= seqLen) setPhase(P_OK);
    sendJson(200, "{\"ok\":1}");
  } else {
    endGame();
    sendJson(200, "{\"ok\":0}");
  }
}

// Captive portal: send every unknown URL to the game page
void hRedirect() {
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "");
}

void setup() {
  FastLED.addLeds<WS2812B, DATA_PIN, GRB>(leds, NUM_LEDS);
  FastLED.setMaxPowerInVoltsAndMilliamps(5, MAX_MA);
  FastLED.setBrightness(150);
  random16_add_entropy(esp_random());

  prefs.begin("simon", false);
  best = prefs.getUShort("best", 0);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID);
  delay(100);
  dns.start(53, "*", WiFi.softAPIP());

  server.on("/", [] { server.send_P(200, "text/html", PAGE); });
  server.on("/state", hState);
  server.on("/start", hStart);
  server.on("/press", hPress);
  server.onNotFound(hRedirect);
  server.begin();

  effectStart = millis();
}

void loop() {
  dns.processNextRequest();
  server.handleClient();
  static uint32_t lastFrame = 0;
  uint32_t now = millis();
  if (now - lastFrame < 16) return;
  lastFrame = now;
  if (phase == P_IDLE) runShow(now); else runGame(now);
}
