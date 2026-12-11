Build a single-page web app called **CO2 Lovable Light**: the control panel for a small desk light. The light is a 3×3 LED grid and a CO2 sensor on an ESP32-S3 board. The page connects to the board over USB with the **Web Serial API**. There is no backend and no login. Everything happens in the browser.

## What the light does (so the UI makes sense)
The 9 LEDs show the Lovable heart logo (LED 3, top right, is off; it is the notch). LEDs are numbered 1–9, top row first:
```
1 2 3
4 5 6
7 8 9
```
It has three looks, which blend smoothly by CO2 level:
- **Calm** (below ~1250 ppm): the heart in the Lovable gradient (orange, red, pink, purple, blue), with soft bands of light rising from bottom to top.
- **Orange** (from 1250 ppm): the whole heart orange, a little brighter, the wave faster.
- **Red** (above 1500 ppm): red, bright, the wave fast and strong. This means "open a window now".

## The air-quality readout (the most important thing on the page)
Show the current CO2 big, with a plain-language verdict and a scale. Use `state.shown`:
| ppm | Verdict | Text under it |
|---|---|---|
| 800 and below | **Great** | The air is fresh. |
| 800–1000 | **Normal** | Fine for now. |
| 1000–1250 | **Getting stuffy** | Think about airing the room soon. |
| 1250–1500 | **Poor** | Open a window. |
| above 1500 | **Bad** | Open a window now. |

Under it, a horizontal scale from 400 to 2000 ppm with the five bands in colour (green, light green, yellow, orange, red), the thresholds labelled, and a marker sliding smoothly to the current value.

Next to it, a small legend, **"What the light is telling you"**, with three items, each with a tiny drawing of the 3×3 grid in that look:
- **Below 1250 ppm:** the Lovable logo in its colours. All good.
- **Above 1250 ppm:** pulsing orange. Time to open a window.
- **Above 1500 ppm:** pulsing red. Open a window now.
Highlight the item that matches the current reading.

## Connecting
- One big **Connect** button: `navigator.serial.requestPort({ filters: [{ usbVendorId: 0x303A }] })`, then `port.open({ baudRate: 115200 })`.
- If `navigator.serial` is missing, say: "Open this page in Chrome or Edge on a computer. Web Serial isn't available in this browser." Disable Connect.
- If opening fails, say the port is probably in use by another tab or app, and to close it and try again.
- Text both ways, **one message per line**, ending in `\n`. Read with a TextDecoder and split on newlines, keeping any partial line in a buffer.
- Right after connecting, send `hello`, then `get`.
- A **Disconnect** button releases the reader and writer and closes the port. Handle the cable being pulled: show "Disconnected" and go back to the connect state.

## Messages from the board (JSON lines; ignore any line that isn't JSON, but show it in a small log)
- `{"type":"hello","payload":{"device":"co2-lovable-light","firmware":12,"url":"…","wifi":{…}}}`: sent every 3 s. Use it to confirm it's the right device and show the firmware number. If `device` is something else, warn: "This isn't a CO2 Lovable Light."
- `{"type":"settings","payload":{…}}`: every setting (list below). Fill the controls from it.
- `{"type":"state","payload":{"shown":1180.4,"sensor":1176,"fake":-1,"orange":0.00,"red":0.00,"bright":55.0}}`: 10 times a second. `shown` is the ppm the light is showing, `sensor` the real reading (-1 while warming up), `fake` the test value (-1 = off), `orange`/`red` how far each look is in (0–1), `bright` the current LED brightness (0–255).
- `{"type":"frame","payload":"RRGGBB×9"}`: 50 times a second. 54 hex characters, the 9 LEDs in the order 1–9 above, as the eye sees them. Draw the live grid from this.
- `{"type":"log","payload":"saved to the board"}`: short messages. Show them as a toast.
- `{"type":"boot",…}`: the board restarted. Send `get` again.

## Commands to the board (plain text lines)
- `get`: send all settings
- `set <key> <value>`: change one setting live (numbers as plain decimals, colours as `RRGGBB` without `#`)
- `save`: keep the current settings after power-off
- `defaults`: back to the built-in settings (not kept until `save`)
- `co2 <ppm>`: fake a reading for testing; `co2 auto` goes back to the real sensor
- `stream on` / `stream off`: live frames and state
- `hello`: ask who it is
- `url <link>`: set the website address the board advertises. Offer this in settings as "Board points to: [current page URL] [Update]", with the current `location.origin` prefilled.

**Coalesce slider writes:** while a slider moves, send at most one `set` per key every 20 ms (keep only the latest value per key). Never queue hundreds of writes.

## Real time: as reactive as possible (this will be filmed)
- The board streams `frame` **50 times a second** and `state` **10 times a second**. Never poll; just read the stream.
- Keep the newest `frame` and `state` in refs, **not React state per message**. Draw the grid on a `<canvas>` in a `requestAnimationFrame` loop that always paints the newest frame. No re-render of the page per message.
- Animate the big ppm number and the scale marker every animation frame towards the newest `shown` value (ease ~150 ms), so they glide and never jump. The verdict and legend highlight switch when the value crosses a threshold.
- Read the serial port in a tight loop and parse every complete line as it arrives. Don't batch on a timer.
- Sliders and colour pickers act **while dragging** (`input` events, not `change`): send at most one `set` per key every 20 ms, always the newest value. The board applies it on its next frame (10 ms).
- Fake-ppm presets send `co2 <ppm>` straight away. The light follows within about 0.35 s.
- No spinners, skeletons or fade-in delays once connected. Everything on screen reflects the board right now.

## Settings
Customizing the light (colours, thresholds, animations, WiFi) comes in a later step. For now, only read `settings` to know the current thresholds (`tOrange`, `tRed`) for the legend.

## Layout and design
- **Hero:** the air-quality readout (above) on the left. On the right, a large live render of the 3×3 grid from `frame`: round LEDs with a soft glow on a near-black panel, colours blended additively so it looks like real light, with "LEDs 22%" under it. Stack them on narrow screens.
- **Before connecting**, the hero shows the readout with "–" and an example grid (the logo), plus the Connect button.
- **Test the air:** a fake-ppm slider (400–2600) and preset chips 800 / 1100 / 1250 / 1400 / 1600 / 2200, plus "Use the real sensor".
- **Sticky footer:** "Save to board", "Reset to defaults", "Reload from board". Show a small "Unsaved changes" dot after any `set` until `save`.
- Lovable-style look: warm off-white page, the orange → pink → purple → blue gradient as the accent, rounded cards, generous spacing. Dark mode too.
- Works at phone width. Web Serial only works on desktop, so on phones show the explanation instead of Connect.
- **Before connecting**, show a short how-to: plug the board in with USB-C, click Connect, choose "USB JTAG/serial debug unit". Also say only one tab or app can use the port at a time.

## Notes
- Web Serial does not work inside an iframe without `allow="serial"`, so test on the published URL or open the preview in its own tab.
- Keep all state in memory. Optionally remember the last fake-ppm value in localStorage.
