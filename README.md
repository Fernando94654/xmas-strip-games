# Christmas Simon

A Christmas light show and a Simon Says game for an ESP32 and a WS2812B LED strip, played from your phone.

When nobody is playing, the strip cycles through 7 Christmas effects (multicolor bulbs, candy cane, twinkling stars, comets, snow, golden sleigh, fireplace). Visitors join the ESP32's Wi-Fi, open the game page and repeat the color sequences shown on the strip.

![Poster](poster.png)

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

Requires the ESP32 Arduino core and the FastLED library.

```sh
arduino-cli core install esp32:esp32
arduino-cli lib install FastLED
arduino-cli compile --upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 .
```

Adjust these at the top of `xmas_simon.ino`:

- `NUM_LEDS`: LEDs used by the Christmas effects
- `STRIP_LEDS`: LEDs used by the game's 4 color zones
- `MAX_MA`: current limit for your power supply

## How to play

1. Join the **Christmas-Simon** Wi-Fi network (no password). The game page usually opens by itself; otherwise go to http://192.168.4.1.
2. Tap **Start**, watch the sequence on the strip, then repeat it with the 4 colored buttons.
3. Each round adds one color and plays faster. A wrong color or 10 seconds without a press ends the game.
4. Beat the record for a rainbow firework. The record is saved on the ESP32.

Only one person plays at a time; others see the game state on their phones.
