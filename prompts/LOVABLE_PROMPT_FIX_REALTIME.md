The settings don't update the board instantly, and the Calm card uses setting keys the board no longer has. Please fix both.

**1. Make every change reach the board instantly**
- Sliders and colour pickers must send on the `input` event (while dragging), not `change` or blur.
- Don't debounce. Throttle to at most one `set <key> <value>` per key every 20 ms, always sending the newest value. Keep a per-key "pending" map and flush it with a 20 ms interval or `requestAnimationFrame`.
- Write to the port with one long-lived `writer` (get it once after `port.open`, never per message). Encode each command with `TextEncoder` and end it with `\n`. Don't await anything else between writes.
- Update the slider's displayed value from local state immediately. Don't wait for the board to echo it.
- Read the port in a tight loop. Keep the newest `frame` and `state` in refs and paint the live grid with `requestAnimationFrame`. Never set React state for every `frame` message (50 per second), because that is what makes the UI lag.
- Show a tiny "sent" flash or a live dot next to a control when its `set` goes out, so it's visible on camera that the board was updated.

**2. Use the board's current settings (firmware 12)**
Remove the old keys `grad0`–`grad4`, `map` and `colourWave`; the board ignores them. The Calm card becomes:
- A 3×3 grid of colour pickers laid out like the LEDs, keys `led1`…`led9` (top row first, `RRGGBB` without `#`). Each has an Off toggle that sends `000000`. Off LEDs stay off in every look; the heart has `led3` off. Default: `led1 FF4570, led2 FF7A00, led3 000000, led4 A065FF, led5 FF4778, led6 FF4060, led7 5B7CFF, led8 6E75FF, led9 9A66FF`.
- `brightCalm` (1–255, %), `swayCalm` Wave strength (0–1, %), `swayTimeCalm` Wave time (0.3–30 s), and `animCalm` Animation: 0 Rise, 1 Fall, 2 Breathe, 3 Spin, 4 Twinkle, 5 Steady.
- The Orange and Red cards get the same: `cOrange`/`cRed`, `tOrange`/`tRed`, `brightOrange`/`brightRed`, `swayOrange`/`swayRed`, `swayTimeOrange`/`swayTimeRed`, `animOrange`/`animRed`.
- Board card: `reaction`, `layout` (0–3), `mirror` (0/1), `snake` (0/1).
- Fill every control from the `settings` message (send `get` after connecting and after `defaults`). If a key is missing from `settings`, hide that control rather than showing black.

**3. Readable lines from the board**
The board also sends a plain-text line 4 times a second: `CO2 Lovable Light: control it at <url> · ppm: 1182`. Don't show these in the log, because they would flood it. The ppm comes from the JSON `state` messages anyway.
