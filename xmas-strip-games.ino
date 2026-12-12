#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <FastLED.h>
#include "logic.h"

#define DATA_PIN 16
#define NUM_LEDS 120       // whole strip for the Christmas effects
#define STRIP_START 5      // first game LED (index from 0: the 6th LED of the strip)
#define STRIP_LEDS 89      // LEDs used by the games, from STRIP_START to the right
#define MAX_MA 850         // stay under the 1 A supply
#define SHOW_MS 30000      // time per idle effect
#define INPUT_TIMEOUT 10000  // Simon: max wait between presses
#define LAG_MS 40          // tap -> ESP32 delay: Pong/Stopper judge taps where the light was this long ago. Tune in the lab.

const char *AP_SSID = "Christmas-Simon";

CRGB leds[NUM_LEDS];
CRGB prev[NUM_LEDS];
WebServer server(80);    // page + captive portal
WebSocketsServer ws(81);  // game: one open connection per phone, taps arrive in ~10 ms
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

// ---------- Hub: shared game state ----------
const uint8_t P_LOBBY = 0, P_END = 99;
const CRGB ZONE_COL[4] = {CRGB::Red, CRGB::Green, CRGB(255, 150, 0), CRGB::Blue};  // player 1..4 colors
CRGB *const gl = leds + STRIP_START;  // game LEDs: gl[0..STRIP_LEDS-1]

void pongStart();    void pongRun(uint32_t, uint32_t);    void pongPress(uint8_t, int);
void tugStart();     void tugRun(uint32_t, uint32_t);     void tugPress(uint8_t, int);
void drawStart();    void drawRun(uint32_t, uint32_t);    void drawPress(uint8_t, int);
void stopperStart(); void stopperRun(uint32_t, uint32_t); void stopperPress(uint8_t, int);
void raceStart();    void raceRun(uint32_t, uint32_t);    void racePress(uint8_t, int);
void simonStart();   void simonRun(uint32_t, uint32_t);   void simonPress(uint8_t, int);

struct Game {
  uint8_t minP, maxP;
  bool lowerIsBetter;  // record direction
  void (*start)();
  void (*run)(uint32_t t, uint32_t now);  // draw one frame; t = ms since phaseStart
  void (*press)(uint8_t slot, int c);
};

// Same order as the G list in the web page
const Game games[] = {
  {2, 2, false, pongStart, pongRun, pongPress},           // 0 Ping Pong, record: longest rally
  {2, 2, false, tugStart, tugRun, tugPress},              // 1 Tug of war
  {2, 2, true, drawStart, drawRun, drawPress},            // 2 Quick draw, record: fastest ms
  {1, 1, false, stopperStart, stopperRun, stopperPress},  // 3 Stopper, record: level
  {2, 4, false, raceStart, raceRun, racePress},           // 4 Race
  {1, 1, false, simonStart, simonRun, simonPress},        // 5 Simon, record: round
};
const uint8_t N_GAMES = sizeof(games) / sizeof(games[0]);
const uint8_t SIMON = 5;

int8_t cur = -1;  // game being played, -1 = idle show
uint8_t phase = P_LOBBY, nPlayers = 0;
uint32_t phaseStart = 0, lastPress = 0;
uint8_t plNum[4];  // websocket client of each player slot
int16_t v[4];  // per-game values shown on the phones
uint16_t rec[N_GAMES];
int8_t lastG = -1, endW = -1;
int16_t endS = 0;
bool endRec = false;

void setPhase(uint8_t p) { phase = p; phaseStart = millis(); }
void clearStrip() { fill_solid(leds, NUM_LEDS, CRGB::Black); }

// P1 score as red dots from the left end, P2 as green dots from the right end
void drawScores(int a, int b) {
  for (int i = 0; i < a; i++) gl[i * 2] = ZONE_COL[0];
  for (int i = 0; i < b; i++) gl[STRIP_LEDS - 1 - i * 2] = ZONE_COL[1];
}

void goIdle() {
  cur = -1;
  nPlayers = 0;
  nextEffect(millis());
}

void beginGame() {
  memset(v, 0, sizeof(v));
  lastPress = millis();
  games[cur].start();
}

// winner = player slot, or -1 for a solo game; score feeds the lab record (0 = none)
void gameOver(int8_t winner, int16_t score) {
  bool lower = games[cur].lowerIsBetter;
  endRec = score > 0 && (rec[cur] == 0 || (lower ? score < rec[cur] : score > rec[cur]));
  if (endRec) {
    rec[cur] = score;
    char key[8];
    snprintf(key, sizeof(key), "r%d", cur);
    prefs.putUShort(key, score);
  }
  lastG = cur;
  endW = winner;
  endS = score;
  setPhase(P_END);
}

void runLobby(uint32_t t) {
  clearStrip();
  const Game &g = games[cur];
  int len = STRIP_LEDS / g.maxP;
  for (int i = 0; i < g.maxP; i++) {  // a block per seat: taken = breathing, free = blinking dim
    CRGB c = ZONE_COL[i];
    c.nscale8(i < nPlayers ? beatsin8(40, 120, 255) : (t % 1000) < 500 ? 25 : 0);
    fill_solid(gl + i * len + 2, len - 4, c);
  }
  if (g.maxP > g.minP && nPlayers >= g.minP && t > 15000) beginGame();  // race: go with who's there
  else if (t > 30000) goIdle();
}

void runEnd(uint32_t t) {
  clearStrip();
  if (endW >= 0) {  // winner's color
    CRGB c = ZONE_COL[endW];
    c.nscale8(beatsin8(80, 60, 255));
    fill_solid(gl, STRIP_LEDS, c);
  } else if (endRec) {  // solo record: rainbow
    fill_rainbow(gl, STRIP_LEDS, t / 4, 7);
  } else if (t < 1500) {  // solo game over: red blinks, then score as gold LEDs
    if ((t % 500) < 250) fill_solid(gl, STRIP_LEDS, CRGB::Red);
  } else {
    for (int i = 0; i < endS && i < STRIP_LEDS; i++) gl[i] = CRGB(255, 170, 30);
  }
  if (endRec) for (int i = 0; i < 6; i++) gl[random16(STRIP_LEDS)] = CRGB::White;
  if (t > 5000) goIdle();
}

// ---------- Web ----------
const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Christmas Games</title>
<style>
body{margin:0;font-family:system-ui,sans-serif;background:#0b3d2a;color:#fff;text-align:center;padding:16px;box-sizing:border-box}
[hidden]{display:none!important}
h1{margin:6px 0 2px;font-size:30px}
#msg{font-size:19px;min-height:2.8em;margin:8px auto;max-width:420px}
#hub{display:grid;grid-template-columns:1fr 1fr;gap:12px;width:min(92vw,440px);margin:0 auto}
.card{border:0;border-radius:18px;padding:18px 8px;background:#ffffff22;color:#fff;font-size:19px;font-weight:700;touch-action:manipulation}
.card small{display:block;font-weight:400;font-size:13px;color:#cfe3d8;margin-top:4px}
#grid{display:grid;grid-template-columns:1fr 1fr;gap:14px;width:min(88vw,400px);margin:0 auto}
.b{aspect-ratio:1;border:0;border-radius:24px;opacity:.35;transition:opacity .15s,transform .08s;touch-action:manipulation}
.b.on{opacity:1}.b.hit{transform:scale(.9);filter:brightness(1.7)}
#big{width:min(80vw,340px);aspect-ratio:1;border:0;border-radius:50%;font-size:44px;font-weight:800;color:#fff;touch-action:manipulation;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none;transition:transform .06s}
#big.hit{transform:scale(.92);filter:brightness(1.4)}
#join{margin-top:18px;font-size:22px;padding:14px 44px;border:0;border-radius:40px;background:#fff;color:#0b3d2a;font-weight:700}
#sc{margin-top:12px;color:#cfe3d8}
</style></head><body>
<h1>Christmas Games</h1>
<div id="msg">Connecting...</div>
<div id="hub" hidden></div>
<div id="grid" hidden>
<button class="b" data-c="0" style="background:#e02424" aria-label="red"></button>
<button class="b" data-c="1" style="background:#1fb35a" aria-label="green"></button>
<button class="b" data-c="2" style="background:#ffa21a" aria-label="gold"></button>
<button class="b" data-c="3" style="background:#2f6bff" aria-label="blue"></button>
</div>
<button id="big" hidden></button>
<button id="join" hidden>Join</button>
<div id="sc"></div>
<script>
{
let ws=null,myG=-1,mySlot=-1,ac=null,taps=0,st=null;
const $=id=>document.getElementById(id),btns=[...document.querySelectorAll('.b')],F=[330,392,494,587];
const COL=['#e02424','#1fb35a','#ffa21a','#2f6bff'],CN=['Red','Green','Gold','Blue'];
// name, players, button, record label, mash (taps sent in batches), max players. Same order as games[] in the sketch.
const G=[['Ping Pong','2 players','HIT','longest rally',0,2],['Tug of War','2 players','PULL','',1,2],['Quick Draw','2 players','FIRE','fastest (ms)',0,2],
['Stopper','1 player','STOP','best level',0,1],['Race','2-4 players','RUN','',1,4],['Simon','1 player','','best round',0,1]];
function beep(c){try{ac=ac||new(window.AudioContext||window.webkitAudioContext)();const o=ac.createOscillator(),g=ac.createGain();o.frequency.value=F[c]||660;o.connect(g);g.connect(ac.destination);g.gain.setValueAtTime(.25,ac.currentTime);g.gain.exponentialRampToValueAtTime(.001,ac.currentTime+.2);o.start();o.stop(ac.currentTime+.2)}catch(e){}}
function tx(s){if(ws&&ws.readyState==1)ws.send(s)}
function send(c){tx('p'+c)}
function join(g){beep(4);tx('j'+g)}
G.forEach((g,i)=>{const b=document.createElement('button');b.className='card';b.onclick=()=>join(i);$('hub').append(b)});
const cards=[...$('hub').children];
function result(s){
  const L=G[s.lg][3];let t=s.w>=0?(s.w==mySlot&&s.lg==myG?'You win!':CN[s.w]+' wins!'):'Game over! Score: '+s.s+'.';
  if(s.w>=0&&s.s&&L)t+=' '+L[0].toUpperCase()+L.slice(1)+': '+s.s+'.';
  return s.nr?t+' New lab record!':t;
}
function render(s){
  st=s;const g=s.g,p=s.p,me=s.me,v=s.v,play=g>=0&&me>=0;let m;
  if(play){myG=g;mySlot=me}
  if(g<0)m=myG>=0&&s.lg==myG?result(s)+' Play again?':'Pick a game!';
  else if(!play)m=p==0?G[g][0]+' is waiting for players ('+s.n+'/'+G[g][5]+'). Join in!':p==99?result(s):G[g][0]+' is on. Watch the strip!';
  else if(p==0)m='Waiting for players ('+s.n+'/'+G[g][5]+')...'+(g==4&&me==0&&s.n>=2?' Tap START when everyone is in.':'');
  else if(p==99)m=result(s);
  else{
    const you='You are '+CN[me]+(g<3?(me?', right end':', left end'):'')+'. ';
    m=[you+'Score '+v[0]+' - '+v[1]+(p==2?' · rally '+v[2]:''),
       you+(p==1?'Get ready...':'PULL!'),
       p==1?you+'Round '+v[3]+' · '+v[0]+' - '+v[1]:p==2?'Wait for GREEN...':p==3?'FIRE!':v[2]?v[2]+' ms':'False start!',
       'Level '+v[0]+'. Stop the light in the gold zone.',
       you+(p==1?'Get ready...':'Position '+v[me]+' / '+(s.L-1)),
       ['','Get ready...','Watch the strip...','Your turn! '+v[1]+' / '+v[0],'Nice! Next round...'][p]][g];
  }
  $('msg').textContent=m;
  $('hub').hidden=g>=0;
  cards.forEach((b,i)=>{const h=G[i][0]+'<small>'+G[i][1]+(s.r[i]&&G[i][3]?' · '+G[i][3]+' '+s.r[i]:'')+'</small>';if(b.innerHTML!=h)b.innerHTML=h});
  $('join').hidden=!(g>=0&&!play&&p==0&&s.n<G[g][5]);
  $('grid').hidden=!(play&&g==5);
  btns.forEach(b=>b.classList.toggle('on',play&&g==5&&p==3));
  const big=play&&g!=5&&p!=99&&(p!=0||(g==4&&me==0&&s.n>=2));
  $('big').hidden=!big;
  if(big){$('big').style.background=COL[me];$('big').textContent=p==0?'START':G[g][2]}
  $('sc').textContent=g>=0?G[g][0]+' · '+s.n+' player'+(s.n>1?'s':''):'';
}
// the ESP32 pushes the state ~10 times a second; taps go back on the same open connection
function connect(){ws=new WebSocket('ws://'+location.hostname+':81/');ws.onmessage=e=>render(JSON.parse(e.data));
  ws.onclose=()=>{$('msg').textContent='Reconnecting...';setTimeout(connect,1000)}}
btns.forEach(b=>b.addEventListener('pointerdown',e=>{
  if(!b.classList.contains('on'))return;
  e.preventDefault();const c=+b.dataset.c;beep(c);
  b.classList.add('hit');setTimeout(()=>b.classList.remove('hit'),150);
  send(c);
}));
$('big').addEventListener('pointerdown',e=>{
  e.preventDefault();if(!st||st.me<0)return;
  const b=$('big');b.classList.add('hit');setTimeout(()=>b.classList.remove('hit'),90);
  beep(st.me);
  if(st.p!=0&&G[st.g][4])taps++;else send(1);
});
$('big').addEventListener('contextmenu',e=>e.preventDefault());
$('join').addEventListener('click',()=>st&&join(st.g));
setInterval(()=>{if(taps){send(taps);taps=0}},100);
connect();
}
</script></body></html>)HTML";

int8_t slotOf(uint8_t num) {
  if (cur >= 0)
    for (int i = 0; i < nPlayers; i++) if (plNum[i] == num) return i;
  return -1;
}

void sendState(uint8_t num) {
  char buf[240];
  int n = snprintf(buf, sizeof(buf),
           "{\"L\":%d,\"g\":%d,\"p\":%u,\"me\":%d,\"n\":%u,\"v\":[%d,%d,%d,%d],\"lg\":%d,\"w\":%d,\"s\":%d,\"nr\":%d,"
           "\"r\":[%u,%u,%u,%u,%u,%u]}",
           STRIP_LEDS, cur, phase, slotOf(num), nPlayers, v[0], v[1], v[2], v[3], lastG, endW, endS, endRec,
           rec[0], rec[1], rec[2], rec[3], rec[4], rec[5]);
  ws.sendTXT(num, buf, n);
}

// Create the lobby for game g, or take the next free seat in it
void join(uint8_t num, int g) {
  if (g < 0 || g >= N_GAMES || slotOf(num) >= 0) return;
  if (cur < 0) { cur = g; nPlayers = 0; setPhase(P_LOBBY); }
  if (cur != g || phase != P_LOBBY || nPlayers >= games[cur].maxP) return;
  plNum[nPlayers++] = num;
  if (nPlayers == games[cur].maxP) beginGame();
}

void press(uint8_t num, int c) {
  int8_t s = slotOf(num);
  if (s < 0) return;
  lastPress = millis();
  if (phase == P_LOBBY) { if (s == 0 && nPlayers >= games[cur].minP) beginGame(); }  // race host starts early
  else if (phase != P_END) games[cur].press(s, c);
}

// Messages from a phone: "j<game>" join, "p<n>" tap (n = button for Simon, batched taps for mash games)
void onWs(uint8_t num, WStype_t type, uint8_t *data, size_t len) {
  if (type == WStype_CONNECTED) sendState(num);
  else if (type == WStype_DISCONNECTED) { if (slotOf(num) >= 0 && phase != P_END) goIdle(); }  // a player left
  else if (type == WStype_TEXT && len >= 2) {
    int arg = atoi((const char *)data + 1);
    if (data[0] == 'j') join(num, arg);
    else if (data[0] == 'p') press(num, arg);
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
  for (int i = 0; i < N_GAMES; i++) {
    char key[8];
    snprintf(key, sizeof(key), "r%d", i);
    rec[i] = prefs.getUShort(key, 0);
  }
  if (!rec[SIMON]) rec[SIMON] = prefs.getUShort("best", 0);  // record from the Simon-only version

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID);
  delay(100);
  dns.start(53, "*", WiFi.softAPIP());

  server.on("/", [] { server.send_P(200, "text/html", PAGE); });
  server.onNotFound(hRedirect);
  server.begin();
  ws.onEvent(onWs);
  ws.begin();
  ws.enableHeartbeat(5000, 3000, 2);  // drop phones that vanish without closing (only 5 connections fit)

  effectStart = millis();
}

void loop() {
  dns.processNextRequest();
  server.handleClient();
  ws.loop();
  static uint32_t lastFrame = 0;
  uint32_t now = millis();
  if (now - lastFrame < 16) return;
  lastFrame = now;
  static uint32_t lastPush = 0;
  if (now - lastPush >= 100) {  // state to every phone
    lastPush = now;
    for (uint8_t i = 0; i < WEBSOCKETS_SERVER_CLIENT_MAX; i++) if (ws.clientIsConnected(i)) sendState(i);
  }
  if (cur < 0) { runShow(now); return; }
  // players walked away with the page open: back to the show (closing the page is caught in onWs)
  if (phase != P_LOBBY && phase != P_END && now - lastPress > 60000) { goIdle(); return; }
  uint32_t t = now - phaseStart;
  if (phase == P_LOBBY) runLobby(t);
  else if (phase == P_END) runEnd(t);
  else games[cur].run(t, now);
  FastLED.show();
}
