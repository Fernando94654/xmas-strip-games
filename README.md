# Christmas Games

A Christmas light show and a hub of LED strip games for an ESP32 and a WS2812B strip, played from your phone.

When nobody is playing, the strip cycles through 7 Christmas effects (multicolor bulbs, candy cane, twinkling stars, comets, snow, golden sleigh, fireplace). Visitors join the ESP32's Wi-Fi, open the page, pick a game and play with their phone as the controller.

![Poster](poster.png)

## Games

| Game | Players | How to play |
|---|---|---|
| Ping Pong | 2 | Red owns the left end, green the right. Tap **HIT** when the ball is in your colored zone; hitting it late (close to the end) sends it back faster. Tapping too early locks you out for a moment. First to 5. |
| Tug of War | 2 | Mash **PULL** to drag the white knot to your end. |
| Quick Draw | 2 | The strip glows red, then turns green at a random moment: first to tap **FIRE** wins the round. Tapping before green loses it. Best of 3. |
| Stopper | 1 | Stop the bouncing light inside the gold zone. Each level the zone shrinks and the light speeds up. |
| Race | 2-4 | Mash **RUN** to move your dot to the white finish line. The first player can tap **START** once 2 are in; it starts by itself at 4 players or after 15 s. |
| Simon | 1 | Watch the color sequence, then repeat it. Each round adds one color. |

Lab records (longest rally, fastest draw, best Stopper level, best Simon round) are saved on the ESP32.

## Hardware

- ESP32 dev board
- WS2812B LED strip (5V)
- 5V power supply (1 A works thanks to the built-in current limit)
- Optional: 330 Ω resistor on the data line, 1000 µF capacitor across the strip's 5V/GND

| From | To |
|---|---|
| Supply +5V | Strip +5V |
| Supply GND | Strip GND and ESP32 GND |
| ESP32 GPIO16 | Strip DI (through the 330 Ω resistor) |

## Build and upload

Requires the ESP32 Arduino core and the FastLED and WebSockets (Markus Sattler) libraries.

```sh
arduino-cli core install esp32:esp32
arduino-cli lib install FastLED WebSockets
arduino-cli compile --upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 .
```

Each game lives in its own `.ino` file; the main sketch `xmas-strip-games.ino` has the Wi-Fi, web page, hub and light show. The page is served over HTTP (port 80); the game itself runs over a WebSocket (port 81) so taps arrive without opening a new connection each time. The game math in `logic.h` has a PC test:

```sh
g++ -std=c++17 test/test_logic.cpp -o /tmp/t && /tmp/t
```

Adjust these at the top of the files:

- `NUM_LEDS`: LEDs used by the Christmas effects
- `STRIP_START`, `STRIP_LEDS`: where the game area starts (index from 0) and how many LEDs it uses
- `MAX_MA`: current limit for your power supply
- `LAG_MS`: tap-to-ESP32 delay. Pong and Stopper judge each tap where the light was this long ago. Raise it if hits that look right count as misses, lower it if late hits count.
- `HIT_ZONE`, `LATE_LEDS`, `PONG_START`, `PONG_MAX` (`pong.ino`): Pong difficulty, scaled to `STRIP_LEDS`

## How to play

1. Join the **Christmas-Simon** Wi-Fi network (no password). The page usually opens by itself; otherwise go to http://192.168.4.1.
2. Tap a game. For 2-player games, the second player opens the page and taps **Join**.
3. Play on the strip! The game ends by itself and the strip goes back to the light show.

If players close the page or stop tapping, the game is abandoned and the light show comes back. An unfilled lobby closes after 30 s.
