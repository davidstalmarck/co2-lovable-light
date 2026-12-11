Extend the CO2 Lovable Light app with three things: a **Customize** page, **WiFi logging** to Lovable Cloud, and public **room pages** (e.g. `/atech-office`). Keep the existing Web Serial connection and the live view. If there is already a settings UI, replace it with this one.

## How customizing works
All options are already on the board. Nothing is ever re-flashed. The page changes settings **live** over the open serial connection, and the light changes within 10 ms. **Save to board** stores them in the board's flash, so they survive a power cut.
- Read everything with `get`. The reply is `{"type":"settings","payload":{…}}` with every key below. Fill the controls from it, and again after `defaults`. If a key is missing, hide that control rather than showing black.
- Change one setting: `set <key> <value>`. Colours are `RRGGBB` without `#` (`000000` = off). Numbers are plain decimals.
- While a slider or colour picker moves, send on `input` (not `change`), at most one `set` per key every 20 ms, always the newest value. Keep a per-key pending map and flush it every 20 ms. Use one long-lived writer.
- Show "Unsaved changes" after any `set` until `save`. Buttons: **Save to board** (`save`), **Reset to defaults** (`defaults`), **Undo changes** (`get`).
- Keep the live LED preview (from `frame` messages) visible beside the controls the whole time, sticky on desktop. Paint it from a ref in `requestAnimationFrame`, never with React state per message.

## Customize page

### 1. The grid (calm look)
A 3×3 grid of big round swatches, laid out exactly like the LEDs. Each one has a colour picker; clicking it opens the picker. Keys `led1`…`led9`, top row first:
```
led1 led2 led3
led4 led5 led6
led7 led8 led9
```
- Each swatch has an **Off** toggle (sets `000000`). Off LEDs stay off in every look, which is how the heart shape is made. The default has `led3` off.
- Palette chips to apply in one click (send the 9 `set`s): **Lovable heart** (default: `FF4570 FF7A00 000000 A065FF FF4778 FF4060 5B7CFF 6E75FF 9A66FF`), **Sunset**, **Ocean**, **All white**, **Rainbow**. Make up the last four with nice colours.
- A "Copy colour to all" action on each swatch.

### 2. Air-quality thresholds
- `tOrange`: "Turns orange at", 400–4000 ppm, step 10 (default 1250)
- `tRed`: "Turns red at", 400–5000 ppm, step 10 (default 1500)
Show both as draggable markers on the same colour scale as the live view. Keep `tRed` above `tOrange`.

### 3. The three looks (one card each: Calm, Orange, Red)
| Setting | Calm | Orange | Red | Range |
|---|---|---|---|---|
| Colour | (the grid above) | `cOrange` | `cRed` | colour |
| Brightness | `brightCalm` | `brightOrange` | `brightRed` | 1–255, show as % |
| Animation | `animCalm` | `animOrange` | `animRed` | 0–5 (below) |
| Strength | `swayCalm` | `swayOrange` | `swayRed` | 0–1, show as % |
| Speed (seconds per cycle) | `swayTimeCalm` | `swayTimeOrange` | `swayTimeRed` | 0.3–30 s |

Animations, as a segmented control with a tiny looping 3×3 icon for each:
`0` Rise (bands of light move bottom → top), `1` Fall (top → bottom), `2` Breathe (all together), `3` Spin (a light runs clockwise round the edge), `4` Twinkle (each LED on its own), `5` Steady (no movement).

Add a **"Preview this look"** button on each card. It sends `co2 <ppm>` (Calm: 700, Orange: `tOrange` + 50, Red: `tRed` + 100) so the board shows that look now, and switches to "Back to real air" (`co2 auto`).

Defaults are kept dim so the LEDs read well on camera: 20 / 30 / 50 out of 255.

### 4. Board
- `reaction`: "Reaction time" 0.05–10 s, how fast the light follows a new reading
- `layout`: "Turn" 0–3 (0°, 90°, 180°, 270°)
- `mirror`: "Mirror" 0/1 toggle
- `snake`: "LED wiring" 0/1 (Straight / Snake)

### 5. Presets
- **Save as preset**: store the current settings (all keys) under a name in Lovable Cloud (table `presets`: `id`, `name`, `settings` jsonb, `created_at`).
- Show presets as cards with a small 3×3 colour preview. **Apply** sends all the `set`s (paced 10 ms apart), then reminds the user to Save to board.
- Export / import a preset as JSON.

## WiFi, room and logging (a card on the Customize page)

### Commands
Send these as **JSON lines**, so spaces and symbols survive. They are stored on the board immediately (no Save needed):
```
{"action":"wifi_ssid","value":"My Network"}
{"action":"wifi_pass","value":"secret"}
{"action":"post_url","value":"https://…"}
{"action":"post_every","value":"30"}
{"action":"wifi_forget","value":""}
{"action":"room","value":"atech-office"}
{"action":"url","value":"https://<this site's origin>"}
```
The board reports everything in its `hello` message (every 3 s, and right after each of these):
`{"type":"hello","payload":{"device":"co2-lovable-light","firmware":12,"url":"https://<site>","room":"atech-office","page":"https://<site>/atech-office","wifi":{"state":"off|connecting|connected","ssid":"…","ip":"…","post_url":"…","post_every":30,"last_code":200,"last_post_s_ago":12}}}`

The board also prints a plain-text line 4 times a second: `CO2 Lovable Light: control it at https://<site>/atech-office · ppm: 1182`. Don't show those in the log.

### The card
- **WiFi:** network name, password (never shown again; the board doesn't send it back), upload interval (5–3600 s). Buttons: **Connect board to WiFi**, **Forget WiFi**. Hint: the board only joins **2.4 GHz** networks.
- **Status pill:** Off / Connecting… / Connected (show the IP), plus "Last upload: 12 s ago · OK" (2xx) or the error code. `last_code` below 0 means the request failed before reaching the server.
- **Room:** a dropdown of existing rooms plus "New room…" (type a name; show the slug it becomes, e.g. "Atech Office" → `atech-office`). **Set room** sends the `room` action and upserts the room's display name in `rooms`.
- **Upload address:** a **"Use this app's endpoint"** button fills `post_url` with the `co2-ingest` function URL plus `?key=…` and sends it to the board.
- **The board's link:** show `hello.page` with Copy and Open buttons, and a QR code of it (to print and stick next to the light). If `hello.url` isn't this site's origin, offer **Point the board here** (sends the `url` action with `location.origin`).

## Lovable Cloud
- **Table `co2_readings`:** `id`, `device` text, `room` text, `ppm` int, `sensor` int, `fake` bool, `look` text, `created_at` timestamptz default now(). Index on `(room, created_at)`.
- **Table `rooms`:** `slug` (primary key, a–z 0–9 dashes), `name` (display name, e.g. "Atech Office"), `created_at`.
- **Edge function `co2-ingest`:** accepts `POST` with
  `{"device":"co2-lovable-light","room":"atech-office","ppm":1180,"sensor":1176,"fake":false,"look":"calm","uptime_s":3600}`.
  - Check a secret in the query string (`?key=…`, stored as a function secret).
  - Validate the fields, lowercase and clean the room slug (default `unknown`), insert a row, and return 204.
  - If the room is new, create it in `rooms` with a name made from the slug ("atech-office" → "Atech Office").
  - Turn off JWT verification for this function only; the key protects it.
- **Access:** anyone can read readings and rooms. Only the edge function writes readings.
- Enable Realtime on `co2_readings`.

## Pages
- **`/` (home):** keep the connect / live view, and add a **Rooms** list: one card per room with its name, latest ppm, verdict colour and "updated … ago", linking to `/:room`.
- **`/customize`:** everything above.
- **`/:room`** (e.g. `/atech-office`): the room's public page, which is what people reach from the board's link. It works **without** a USB connection, from the uploaded readings.
  - The room name, and the latest ppm huge, with the verdict and its text, using the same thresholds as the live view:

    | ppm | Verdict | Text |
    |---|---|---|
    | 800 and below | Great | The air is fresh. |
    | 800–1000 | Normal | Fine for now. |
    | 1000–1250 | Getting stuffy | Think about airing the room soon. |
    | 1250–1500 | Poor | Open a window. |
    | above 1500 | Bad | Open a window now. |
  - A drawing of the 3×3 light as it looks at that level (logo / pulsing orange / pulsing red).
  - "Updated 12 s ago". Subscribe to new rows with Realtime, so the number changes the moment an upload lands, no reload; animate it gliding to each new value.
  - A chart of the last hour (toggle 24 h / 7 days) with the 1250 and 1500 lines and coloured bands. Hide readings with `fake = true` by default, with a toggle to show them.
  - If the latest reading is older than 3× the upload interval (or 5 min), show "This light hasn't reported for a while" instead of a stale verdict.
  - If the room has no readings yet: "No readings from this room yet. Connect its light to WiFi to start."
  - If a board is connected over Web Serial and its `hello.room` matches this page, show the live USB values instead (10 updates/s) with a "Live via USB" badge.

## Notes
- Room slugs go straight into URLs. Lowercase them and allow only a–z, 0–9 and `-`, both in the UI and in the edge function.
- Register your own routes (`/customize` and so on) before `/:room`, and treat any other single path segment as a room.
- Every `set` is cheap. Don't debounce more than 20 ms, because this will be filmed and the board should react while sliders move.
- Web Serial needs Chrome or Edge on desktop and doesn't work inside an iframe. Test on the published URL.
