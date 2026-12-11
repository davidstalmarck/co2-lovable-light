# CO2 Lovable Light

A 3×3 LED light for your desk that shows the air quality. It uses an Atech ESP32-S3 board with an SCD40 CO2 sensor and a 3×3 NeoPixel grid.

| CO2 | What the light does |
|---|---|
| below 1250 ppm | The Lovable heart logo, each LED in its own colour, with soft bands of light rising from the bottom |
| from 1250 ppm | All orange, a little brighter and faster: time to open a window |
| above 1500 ppm | Red, bright, lots of motion: open a window now |

The looks blend smoothly into each other. Colours are mixed in linear light and the frame is redrawn every 10 ms. The brightness defaults (20/30/50 out of 255) are kept low so it looks good on camera.

## What's in here

| Path | What it is |
|---|---|
| `src/main.cpp` | The firmware: the looks, animations, settings, USB serial control, and optional WiFi upload |
| `src/pins.h` | The pin map for the **Atech 10-port board**: CO2 sensor on port 1, LEDs on port 2 |
| `src/pins_tiny_board.h` | The pin map for the **Atech Tiny 4-port board**: LEDs on port 1, CO2 sensor on port 2. Copy it over `pins.h` to build for that board. |
| `platformio.ini` | The PlatformIO build settings (ESP32-S3, Arduino) |
| `prompts/` | The prompts for building the web control panel in Lovable: the live view over Web Serial, then the Customize page, WiFi and room pages |
| `web/preview.html` | A browser simulation of the animation |
| `web/control.html` | An early local Web Serial control page. It uses older setting names; the Lovable app replaces it. |

## Building

Two parts are **not included** because they come from private Atech repositories:
- the module drivers in `lib/` (SCD40, NeoPixel grid, software I2C)
- the generated USB link in `src/transport.*` and `src/wifi_gateway.h`, which provides `p2p_next_command()` and `p2p_transport_setup()` / `p2p_transport_loop()`

With those in place, build and flash with:

```
pio run -t upload --upload-port /dev/cu.usbmodemXXXX
```

## Controlling it over USB serial

Open the port at 115200 baud and send one command per line:

```
get                      every setting as one JSON line
set <key> <value>        change a setting live (colours RRGGBB, 000000 = off)
save | defaults          keep the settings / go back to the built-in ones
co2 <ppm> | co2 auto     fake a reading / go back to the sensor
stream on | off          live frames (50/s) and state (10/s)
hello                    who this is, its website, and the WiFi status
url <link>               the website the board points to
room <name>              this board's page on that website (a-z 0-9 -)
```

Send WiFi settings as JSON lines so spaces and symbols survive, for example `{"action":"wifi_ssid","value":"My Network"}`. The WiFi actions are `wifi_ssid`, `wifi_pass`, `post_url`, `post_every` and `wifi_forget`. Once connected, the board POSTs `{"device","room","ppm","sensor","fake","look","uptime_s"}` to `post_url` every `post_every` seconds.

Settings keys: `led1`…`led9`, `cOrange`, `cRed`, `tOrange`, `tRed`, `brightCalm/Orange/Red`, `swayCalm/Orange/Red`, `swayTimeCalm/Orange/Red`, `animCalm/Orange/Red` (0 rise, 1 fall, 2 breathe, 3 spin, 4 twinkle, 5 steady), `reaction`, `layout`, `mirror`, `snake`.
