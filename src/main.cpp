// CO2 Lovable Light — Atech 10-port board (pins.h)
//   port 1: CO2 sensor (SCD40)  port 2: LED grid (3x3)
// For the Tiny 4-port board (LEDs on port 1), use pins_tiny_board.h as pins.h.
//
// Three looks, blended smoothly by the CO2 level (defaults; all are settings):
//
//   calm     below ~1250 ppm   each LED its own colour (led1..led9: the
//                              Lovable heart, LED 3 off); bands of light rise
//   orange   from 1250 ppm     all orange, a little brighter, faster
//   red      above 1500 ppm    all red, bright, fast and strong
//
// Each look picks an animation: 0 rise, 1 fall, 2 breathe, 3 spin, 4 twinkle,
// 5 steady. Everything is computed in linear light and drawn every ~10 ms.
//
// Optional WiFi: with a network and a URL set, the board POSTs the CO2 level
// as JSON every `post_every` seconds, from its own task so the light never
// stutters.
//
// USB serial control (115200, one command per line):
//   get                  every setting as one JSON line
//   set <key> <value>    change a setting live (colours RRGGBB, 000000 = off)
//   save | defaults      keep the settings / back to the built-in ones
//   co2 <ppm> | co2 auto fake a reading / back to the sensor
//   stream on | off      live frames (50/s) and state (10/s)
//   hello                who this is, its website, and the WiFi status
//   url <link>           the website the board advertises
//   room <name>          this board's page on it (a-z 0-9 -): url/room, and
//                        the `room` field in every POST
// WiFi (send as JSON so spaces survive, e.g. {"action":"wifi_ssid","value":"My Net"}):
//   wifi_ssid <name>, wifi_pass <password>, post_url <https://...>,
//   post_every <seconds>, wifi_forget
// Every 3 s the board says hello by itself, with the website's link.

#include <Arduino.h>
#include <math.h>
#include <string.h>
#include <Preferences.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "esp_system.h"
#include "pins.h"
#include "transport.h"
#include <i2c_software.h>
#include <modules/led/neopixel.h>
#include <modules/air_quality/scd40.h>

SoftwareI2C scd40_air_quality_i2c(PIN_SCD40_AIR_QUALITY_SDA, PIN_SCD40_AIR_QUALITY_SCL);
NeoPixelGrid neopixel_grid(PIN_NEOPIXEL_GRID_A, PIN_NEOPIXEL_GRID_B);
SCD40 scd40_air_quality(&scd40_air_quality_i2c);

static const uint32_t FRAME_US = 10000;   // ~100 frames per second
static const char *DEVICE = "co2-lovable-light";

// --------------------------------------------------------------- settings ---
enum Anim { RISE = 0, FALL, BREATHE, SPIN, TWINKLE, STEADY };

struct Settings {
    uint32_t version;
    uint32_t led[9];                      // calm colour per LED, 1-9 top row first; 0 = off
    uint32_t cOrange, cRed;
    float tOrange, tRed;                  // ppm where each look is fully in
    float brightCalm, brightOrange, brightRed;   // out of 255
    float swayCalm, swayOrange, swayRed;         // animation strength 0..1
    float swayTimeCalm, swayTimeOrange, swayTimeRed;   // s per cycle
    float animCalm, animOrange, animRed;         // Anim
    float reaction;                       // s, how fast the light follows a reading
    float layout;                         // 0..3: quarter turns clockwise
    float snake;                          // 1: the middle row is wired right-to-left
    float mirror;                         // 1: flip left-right
};
static const uint32_t SETTINGS_VERSION = 12;

static const Settings DEFAULTS = {
    SETTINGS_VERSION,
    {0xFF4570, 0xFF7A00, 0x000000,        // the Lovable heart: 3 is the notch
     0xA065FF, 0xFF4778, 0xFF4060,
     0x5B7CFF, 0x6E75FF, 0x9A66FF},
    0xFF6A00, 0xFF0A0A,
    1250, 1500,
    20, 30, 50,                           // kept low: it has to read on camera
    0.45f, 0.50f, 0.70f,
    3.5f, 2.5f, 1.4f,
    RISE, RISE, RISE,
    0.35f, 3, 1, 1,
};
static Settings S = DEFAULTS;
static Preferences prefs;

struct Key { const char *name; char kind; void *ptr; float lo, hi; };  // kind: f=float, c=colour
static Key KEYS[] = {
    {"led1", 'c', &S.led[0], 0, 0}, {"led2", 'c', &S.led[1], 0, 0}, {"led3", 'c', &S.led[2], 0, 0},
    {"led4", 'c', &S.led[3], 0, 0}, {"led5", 'c', &S.led[4], 0, 0}, {"led6", 'c', &S.led[5], 0, 0},
    {"led7", 'c', &S.led[6], 0, 0}, {"led8", 'c', &S.led[7], 0, 0}, {"led9", 'c', &S.led[8], 0, 0},
    {"cOrange", 'c', &S.cOrange, 0, 0}, {"cRed", 'c', &S.cRed, 0, 0},
    {"tOrange", 'f', &S.tOrange, 400, 5000}, {"tRed", 'f', &S.tRed, 400, 5000},
    {"brightCalm", 'f', &S.brightCalm, 1, 255}, {"brightOrange", 'f', &S.brightOrange, 1, 255},
    {"brightRed", 'f', &S.brightRed, 1, 255},
    {"swayCalm", 'f', &S.swayCalm, 0, 1}, {"swayOrange", 'f', &S.swayOrange, 0, 1}, {"swayRed", 'f', &S.swayRed, 0, 1},
    {"swayTimeCalm", 'f', &S.swayTimeCalm, 0.3f, 30}, {"swayTimeOrange", 'f', &S.swayTimeOrange, 0.3f, 30},
    {"swayTimeRed", 'f', &S.swayTimeRed, 0.3f, 30},
    {"animCalm", 'f', &S.animCalm, 0, 5}, {"animOrange", 'f', &S.animOrange, 0, 5}, {"animRed", 'f', &S.animRed, 0, 5},
    {"reaction", 'f', &S.reaction, 0.05f, 10}, {"layout", 'f', &S.layout, 0, 3},
    {"snake", 'f', &S.snake, 0, 1}, {"mirror", 'f', &S.mirror, 0, 1},
};

// ------------------------------------------------------------- colour math ---
struct Col { float r, g, b; };

static inline float toLinear(uint8_t c) { return powf(c / 255.0f, 2.2f); }
static Col hexLin(uint32_t hex) {
    return { toLinear(hex >> 16), toLinear((hex >> 8) & 0xFF), toLinear(hex & 0xFF) };
}
static inline Col mix(const Col &a, const Col &b, float t) {
    return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}
static inline Col scale(const Col &a, float k) { return { a.r * k, a.g * k, a.b * k }; }
static inline float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static inline float smooth(float e0, float e1, float x) {
    if (e1 <= e0) return x >= e0 ? 1.0f : 0.0f;
    float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3 - 2 * t);
}
static inline float perceived(float v) { return powf(clamp01(v), 2.2f); }   // eye -> linear light
static inline float ease(float cur, float target, float dt, float tau) {
    return cur + (target - cur) * (1 - expf(-dt / tau));
}

static Col LED[9], ORANGE, RED;   // linear copies, rebuilt when a colour changes
static void applyColours() {
    for (int i = 0; i < 9; i++) LED[i] = hexLin(S.led[i]);
    ORANGE = hexLin(S.cOrange); RED = hexLin(S.cRed);
}

// --------------------------------------------------------------- CO2 state ---
static volatile bool  haveReading = false;
static volatile float co2Shown = 0;
static volatile int   co2Raw = -1;
static volatile int   fakePpm = -1;
static volatile float lookOrange = 0, lookRed = 0;
static bool  streaming = true;
static char  webUrl[120] = "https://co2-lovable-light.lovable.app";
static char  room[41] = "atech-office";   // this board's page on the site: webUrl/room

// The link the board advertises: the site, plus this board's room page.
static void pageUrl(char *out, size_t cap) {
    if (room[0]) snprintf(out, cap, "%s/%s", webUrl, room);
    else snprintf(out, cap, "%s", webUrl);
}

// ------------------------------------------------------------------- WiFi ---
// Written by the main loop (commands), read by the network task. Guarded.
static portMUX_TYPE netMux = portMUX_INITIALIZER_UNLOCKED;
static char  netSsid[33] = "", netPass[65] = "", postUrl[200] = "";
static float postEvery = 30;
static volatile bool netDirty = true;
// Written by the network task, read for `hello`.
static volatile int  netState = 0;          // 0 off, 1 connecting, 2 connected
static volatile int  lastPostCode = 0;      // HTTP status, or a negative HTTPClient error
static volatile uint32_t lastPostMs = 0;
static char netIp[16] = "";

static void netTask(void *) {
    char ssid[33] = "", pass[65] = "", url[200] = "";
    float every = 30;
    uint32_t joinStarted = 0;
    for (;;) {
        if (netDirty) {
            portENTER_CRITICAL(&netMux);
            strcpy(ssid, netSsid); strcpy(pass, netPass); strcpy(url, postUrl); every = postEvery;
            netDirty = false;
            portEXIT_CRITICAL(&netMux);
            WiFi.disconnect(true);
            netState = 0; netIp[0] = 0;
            if (ssid[0]) {
                WiFi.mode(WIFI_STA);
                WiFi.begin(ssid, pass);
                netState = 1; joinStarted = millis();
            } else {
                WiFi.mode(WIFI_OFF);
            }
        }
        if (!ssid[0]) { vTaskDelay(pdMS_TO_TICKS(500)); continue; }

        if (WiFi.status() != WL_CONNECTED) {
            netState = 1; netIp[0] = 0;
            if (millis() - joinStarted > 20000) {          // retry every 20 s
                WiFi.disconnect(); WiFi.begin(ssid, pass); joinStarted = millis();
            }
            vTaskDelay(pdMS_TO_TICKS(250));
            continue;
        }
        if (netState != 2) { netState = 2; strncpy(netIp, WiFi.localIP().toString().c_str(), sizeof netIp - 1); }

        if (url[0] && haveReading && (lastPostMs == 0 || millis() - lastPostMs >= (uint32_t)(every * 1000))) {
            char body[280], roomCopy[41];
            portENTER_CRITICAL(&netMux); strcpy(roomCopy, room); portEXIT_CRITICAL(&netMux);
            const char *look = lookRed > 0.5f ? "red" : lookOrange > 0.5f ? "orange" : "calm";
            snprintf(body, sizeof body,
                     "{\"device\":\"%s\",\"room\":\"%s\",\"ppm\":%.0f,\"sensor\":%d,\"fake\":%s,\"look\":\"%s\",\"uptime_s\":%lu}",
                     DEVICE, roomCopy, (float)co2Shown, (int)co2Raw, fakePpm >= 0 ? "true" : "false", look,
                     (unsigned long)(millis() / 1000));
            HTTPClient http;
            WiFiClientSecure tls;
            WiFiClient plain;
            bool ok;
            if (!strncmp(url, "https://", 8)) { tls.setInsecure(); ok = http.begin(tls, url); }
            else ok = http.begin(plain, url);
            if (ok) {
                http.setTimeout(5000);
                http.addHeader("Content-Type", "application/json");
                lastPostCode = http.POST((uint8_t *)body, strlen(body));
                http.end();
            } else {
                lastPostCode = -100;
            }
            lastPostMs = millis();
            if (lastPostMs == 0) lastPostMs = 1;
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

static void loadNet() {   // runs before the network task starts: no lock needed
    String v;
    v = prefs.getString("ssid", ""); strncpy(netSsid, v.c_str(), sizeof netSsid - 1);
    v = prefs.getString("pass", ""); strncpy(netPass, v.c_str(), sizeof netPass - 1);
    v = prefs.getString("purl", ""); strncpy(postUrl, v.c_str(), sizeof postUrl - 1);
    postEvery = prefs.getFloat("pevery", 30);
    netDirty = true;
}

// -------------------------------------------------------------- dithering ---
static float ditherErr[9][3];
static float curBright = 20;
static uint8_t dither(int led, int ch, float linear) {
    // Dither only where one step is small. Down at 2-4 out of 255 a step is a
    // third of the light, and flipping between steps reads as twitching.
    float raw = clamp01(linear) * curBright;
    if (raw < 16) { ditherErr[led][ch] = 0; return (uint8_t)floorf(raw + 0.5f); }
    float v = raw + ditherErr[led][ch];
    int q = (int)floorf(v + 0.5f);
    if (q < 0) q = 0;
    if (q > 255) q = 255;
    ditherErr[led][ch] = v - q;
    return (uint8_t)q;
}

// ---------------------------------------------------------- settings I/O ---
static void printSettings() {
    Serial.print("{\"type\":\"settings\",\"payload\":{");
    for (size_t i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++) {
        const Key &k = KEYS[i];
        if (i) Serial.print(',');
        if (k.kind == 'c') Serial.printf("\"%s\":\"%06X\"", k.name, (unsigned)*(uint32_t *)k.ptr);
        else Serial.printf("\"%s\":%.3f", k.name, *(float *)k.ptr);
    }
    Serial.println("}}");
}

static bool setKey(const char *name, const char *val) {
    for (auto &k : KEYS) {
        if (strcmp(k.name, name) != 0) continue;
        if (k.kind == 'c') {
            if (*val == '#') val++;
            *(uint32_t *)k.ptr = strtoul(val, nullptr, 16) & 0xFFFFFF;
            applyColours();
        } else {
            float v = atof(val);
            if (v < k.lo) v = k.lo;
            if (v > k.hi) v = k.hi;
            *(float *)k.ptr = v;
        }
        return true;
    }
    return false;
}

static void loadSettings() {
    Settings stored;
    if (prefs.getBytesLength("s") == sizeof(Settings) &&
        prefs.getBytes("s", &stored, sizeof(Settings)) == sizeof(Settings) &&
        stored.version == SETTINGS_VERSION) {
        S = stored;
        Serial.println("{\"type\":\"log\",\"payload\":\"settings loaded from flash\"}");
    }
    applyColours();
}

// ----------------------------------------------------------------- output ---
static void reply(const char *msg) { Serial.printf("{\"type\":\"log\",\"payload\":\"%s\"}\n", msg); }

static void sayHello() {
    const char *st = netState == 2 ? "connected" : netState == 1 ? "connecting" : "off";
    long ago = lastPostMs ? (long)((millis() - lastPostMs) / 1000) : -1;
    portENTER_CRITICAL(&netMux);
    char ssid[33], url[200]; strcpy(ssid, netSsid); strcpy(url, postUrl); float every = postEvery;
    portEXIT_CRITICAL(&netMux);
    char page[170]; pageUrl(page, sizeof page);
    Serial.printf("{\"type\":\"hello\",\"payload\":{\"device\":\"%s\",\"firmware\":%u,\"url\":\"%s\",\"room\":\"%s\",\"page\":\"%s\","
                  "\"wifi\":{\"state\":\"%s\",\"ssid\":\"%s\",\"ip\":\"%s\",\"post_url\":\"%s\","
                  "\"post_every\":%.0f,\"last_code\":%d,\"last_post_s_ago\":%ld}}}\n",
                  DEVICE, (unsigned)SETTINGS_VERSION, webUrl, room, page, st, ssid, netIp, url, every,
                  (int)lastPostCode, ago);
}

// ----------------------------------------------------------------- inputs ---
// The argument of a command: the JSON "value", or the rest of a plain line.
static const char *argOf(const P2PCommand &cmd, const char *verbEnd) {
    if (cmd.value[0]) return cmd.value;
    while (*verbEnd == ' ') verbEnd++;
    return verbEnd;
}

static void readCommands() {
    P2PCommand cmd;
    while (p2p_next_command(&cmd)) {
        // Network commands first, untokenised, so names with spaces survive.
        const char *sp = strchr(cmd.action, ' ');
        size_t vlen = sp ? (size_t)(sp - cmd.action) : strlen(cmd.action);
        char verb0[24] = "";
        if (vlen < sizeof verb0) { memcpy(verb0, cmd.action, vlen); verb0[vlen] = 0; }
        const char *arg = argOf(cmd, cmd.action + vlen);

        if (!strcmp(verb0, "wifi_ssid") || !strcmp(verb0, "wifi_pass") || !strcmp(verb0, "post_url")) {
            portENTER_CRITICAL(&netMux);
            if (!strcmp(verb0, "wifi_ssid")) strlcpy(netSsid, arg, sizeof netSsid);
            else if (!strcmp(verb0, "wifi_pass")) strlcpy(netPass, arg, sizeof netPass);
            else strlcpy(postUrl, arg, sizeof postUrl);
            netDirty = true;
            portEXIT_CRITICAL(&netMux);
            prefs.putString(!strcmp(verb0, "wifi_ssid") ? "ssid" : !strcmp(verb0, "wifi_pass") ? "pass" : "purl", arg);
            reply(!strcmp(verb0, "wifi_pass") ? "wifi password saved" : "saved");
            sayHello();
            continue;
        }
        if (!strcmp(verb0, "post_every")) {
            float v = atof(arg); if (v < 2) v = 2; if (v > 86400) v = 86400;
            portENTER_CRITICAL(&netMux); postEvery = v; netDirty = true; portEXIT_CRITICAL(&netMux);
            prefs.putFloat("pevery", v);
            sayHello();
            continue;
        }
        if (!strcmp(verb0, "wifi_forget")) {
            portENTER_CRITICAL(&netMux); netSsid[0] = netPass[0] = postUrl[0] = 0; netDirty = true; portEXIT_CRITICAL(&netMux);
            prefs.remove("ssid"); prefs.remove("pass"); prefs.remove("purl");
            reply("wifi forgotten");
            sayHello();
            continue;
        }
        if (!strcmp(verb0, "room")) {
            // a-z, 0-9 and dashes only: it becomes part of a web address
            char clean[41]; size_t n = 0;
            for (const char *c = arg; *c && n < sizeof clean - 1; c++) {
                char ch = tolower((unsigned char)*c);
                if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-') clean[n++] = ch;
                else if (ch == ' ' || ch == '_') clean[n++] = '-';
            }
            clean[n] = 0;
            portENTER_CRITICAL(&netMux); strcpy(room, clean); portEXIT_CRITICAL(&netMux);
            prefs.putString("room", room);
            sayHello();
            continue;
        }
        if (!strcmp(verb0, "url")) {
            if (strlen(arg) < sizeof webUrl) { strcpy(webUrl, arg); prefs.putString("url", webUrl); }
            sayHello();
            continue;
        }

        char line[260];
        if (cmd.value[0]) snprintf(line, sizeof line, "%s %s", cmd.action, cmd.value);
        else snprintf(line, sizeof line, "%s", cmd.action);
        char *verb = strtok(line, " ");
        if (!verb) continue;
        char *a = strtok(nullptr, " ");
        char *b = strtok(nullptr, " ");

        if (!strcmp(verb, "get")) printSettings();
        else if (!strcmp(verb, "set") && a && b) {
            if (!setKey(a, b)) reply("unknown setting");
        }
        else if (!strcmp(verb, "save")) {
            prefs.putBytes("s", &S, sizeof(Settings));
            reply("saved to the board");
        }
        else if (!strcmp(verb, "defaults")) {
            S = DEFAULTS; applyColours(); printSettings();
            reply("defaults loaded (send save to keep them)");
        }
        else if (!strcmp(verb, "co2") && a) {
            if (!strcmp(a, "auto")) { fakePpm = -1; reply("co2 from the sensor"); }
            else fakePpm = atoi(a);
        }
        else if (!strcmp(verb, "stream") && a) streaming = !strcmp(a, "on");
        else if (!strcmp(verb, "hello")) sayHello();
        else reply("unknown command");
    }
}

static void readCO2(float dt) {
    if (scd40_air_quality.isReady()) {
        uint16_t raw = scd40_air_quality.readCO2();
        if (raw > 0) co2Raw = raw;
    }
    float target = fakePpm >= 0 ? fakePpm : co2Raw;
    if (target <= 0) return;
    if (!haveReading) { co2Shown = target; haveReading = true; }
    co2Shown = ease(co2Shown, target, dt, S.reaction);
}

// ------------------------------------------------------------------ frame ---
static char frameHex[9 * 6 + 1];
static float swayDepth = 0.45f, swayHz = 1 / 3.5f, swayPhase = 0;

// Logical (row 0 = top, col 0 = left, as you look at it) -> grid position
// (`mirror`, `layout`) -> LED in the chain (`snake`: the middle row runs backwards).
static int position(int row, int col) {
    if (S.mirror >= 0.5f) col = 2 - col;
    int pr = row, pc = col;
    switch ((int)(S.layout + 0.5f) & 3) {
        case 1: pr = col;     pc = 2 - row; break;
        case 2: pr = 2 - row; pc = 2 - col; break;
        case 3: pr = 2 - col; pc = row;     break;
    }
    return pr * 3 + pc;
}
static int ledAt(int pos) {
    const int pr = pos / 3, pc = pos % 3;
    return pr * 3 + ((S.snake >= 0.5f && (pr & 1)) ? 2 - pc : pc);
}

// How lit an LED is by an animation right now, 0..1.
static float animAt(int anim, int row, int col, float phase) {
    switch (anim) {
        case RISE: case FALL: {
            // One soft band travelling up (or down), the next right behind it.
            const float y = (anim == RISE ? 2 - row : row) + 0.15f * col;
            const float L = 4.6f;
            float d = fmodf(y - (phase * L - 1.3f) + L * 1.5f, L) - L * 0.5f;
            return expf(-(d * d) / (2 * 0.75f * 0.75f));
        }
        case BREATHE:
            return 0.5f - 0.5f * cosf(2 * PI * phase);
        case SPIN: {
            // A light running clockwise round the ring; the centre glows half.
            static const int8_t RING[9] = {0, 1, 2, 7, -1, 3, 6, 5, 4};
            const int r = RING[row * 3 + col];
            if (r < 0) return 0.5f;
            float d = r / 8.0f - phase;
            d -= floorf(d + 0.5f);
            return expf(-(d * d) / (2 * 0.11f * 0.11f));
        }
        case TWINKLE: {
            // Each LED breathes on its own: two speeds, scattered starts.
            static const float SPEED[9] = {1, 2, 1, 2, 1, 1, 2, 1, 2};
            static const float START[9] = {0.00f, 0.37f, 0.71f, 0.15f, 0.52f, 0.86f, 0.29f, 0.63f, 0.94f};
            const int i = row * 3 + col;
            return 0.5f - 0.5f * cosf(2 * PI * (phase * SPEED[i] + START[i]));
        }
        default:
            return 1.0f;   // STEADY
    }
}

static void render(float t, float dt) {
    const float ppm = haveReading ? co2Shown : 0;
    lookOrange = smooth(S.tOrange - 60, S.tOrange + 20, ppm);
    lookRed = smooth(S.tRed - 40, S.tRed + 40, ppm);
    const float o = lookOrange, r = lookRed;
    auto byLook = [&](float calm, float orange, float red) {
        float v = calm + (orange - calm) * o;
        return v + (red - v) * r;
    };
    const float wCalm = (1 - o) * (1 - r), wOrange = o * (1 - r), wRed = r;

    // Brightness: three levels, blended in perceived brightness.
    const float pb = byLook(powf(S.brightCalm / 255, 1 / 2.2f), powf(S.brightOrange / 255, 1 / 2.2f),
                            powf(S.brightRed / 255, 1 / 2.2f));
    curBright = 255.0f * powf(pb, 2.2f);
    const float view = curBright / fmaxf(1.0f, fmaxf(S.brightCalm, fmaxf(S.brightOrange, S.brightRed)));

    swayDepth = ease(swayDepth, byLook(S.swayCalm, S.swayOrange, S.swayRed), dt, 0.8f);
    swayHz = ease(swayHz, byLook(1 / S.swayTimeCalm, 1 / S.swayTimeOrange, 1 / S.swayTimeRed), dt, 0.8f);
    swayPhase = fmodf(swayPhase + dt * swayHz, 1.0f);

    const float wake = smooth(0, 1.5f, t);
    const int aCalm = (int)(S.animCalm + 0.5f), aOrange = (int)(S.animOrange + 0.5f), aRed = (int)(S.animRed + 0.5f);

    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            const int i = row * 3 + col, pos = position(row, col), led = ledAt(pos);
            if (S.led[i] == 0) {                     // off in every look: keeps the shape
                neopixel_grid.setPixel(led, 0, 0, 0);
                memcpy(frameHex + i * 6, "000000", 6);
                continue;
            }
            // Each look's animation, blended by how far that look is in.
            float crest = 0;
            if (wCalm > 0) crest += wCalm * animAt(aCalm, row, col, swayPhase);
            if (wOrange > 0) crest += wOrange * animAt(aOrange, row, col, swayPhase);
            if (wRed > 0) crest += wRed * animAt(aRed, row, col, swayPhase);

            const float level = (1.0f - swayDepth) + swayDepth * crest;
            Col c = mix(mix(LED[i], ORANGE, o), RED, r);
            c = mix(c, Col{1, 1, 1}, 0.18f * crest * swayDepth);   // the light lightens as it passes
            Col out = scale(c, perceived(level) * wake);
            neopixel_grid.setPixel(led, dither(led, 0, out.r), dither(led, 1, out.g), dither(led, 2, out.b));

            // For the website: as you see it (LED 1-9), relative to the brightest setting.
            uint8_t rr = 255 * powf(clamp01(out.r * view), 1 / 2.2f), gg = 255 * powf(clamp01(out.g * view), 1 / 2.2f),
                    bb = 255 * powf(clamp01(out.b * view), 1 / 2.2f);
            char hex[7];
            snprintf(hex, sizeof hex, "%02X%02X%02X", rr, gg, bb);
            memcpy(frameHex + i * 6, hex, 6);
        }
    }
    neopixel_grid.show();
}

static void streamState() {
    static uint32_t lastFrame = 0, lastState = 0;
    if (!streaming) return;
    uint32_t now = millis();
    if (now - lastFrame >= 20) {           // 50 fps to the website
        lastFrame = now;
        Serial.printf("{\"type\":\"frame\",\"payload\":\"%s\"}\n", frameHex);
    }
    if (now - lastState >= 100) {          // 10 per second
        lastState = now;
        Serial.printf("{\"type\":\"state\",\"payload\":{\"shown\":%.1f,\"sensor\":%d,\"fake\":%d,"
                      "\"orange\":%.2f,\"red\":%.2f,\"bright\":%.1f}}\n",
                      (float)co2Shown, (int)co2Raw, (int)fakePpm, (float)lookOrange, (float)lookRed, curBright);
    }
}

// ------------------------------------------------------------------ setup ---
static const char *resetReason() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: return "POWERON";   case ESP_RST_EXT: return "EXT";
        case ESP_RST_SW: return "SOFTWARE";       case ESP_RST_PANIC: return "PANIC";
        case ESP_RST_INT_WDT: return "INT_WDT";   case ESP_RST_TASK_WDT: return "TASK_WDT";
        case ESP_RST_WDT: return "WDT";           case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
        default: return "UNKNOWN";
    }
}

void setup() {
    Serial.setRxBufferSize(8192);
    Serial.setTxBufferSize(8192);   // 50 frames/s plus long lines: never cut a line short
    Serial.begin(115200);
    Serial.setTxTimeoutMs(0);
    p2p_transport_setup();

    scd40_air_quality_i2c.begin(100000);
    neopixel_grid.begin();
    scd40_air_quality.begin();

    // Full 8-bit range to the LEDs; brightness is applied in our own maths.
    neopixel_grid.setBrightnessCap(255);
    neopixel_grid.setBrightness(255);

    prefs.begin("co2light", false);
    loadSettings();
    if (prefs.isKey("url")) prefs.getString("url", webUrl, sizeof webUrl);
    if (prefs.isKey("room")) prefs.getString("room", room, sizeof room);
    loadNet();
    // The network lives on core 0, the light on core 1: a slow server never stalls a frame.
    xTaskCreatePinnedToCore(netTask, "net", 8192, nullptr, 1, nullptr, 0);

    Serial.printf("{\"type\":\"boot\",\"payload\":{\"reset_reason\":\"%s\",\"free_heap\":%u,"
                  "\"modules\":[{\"instance\":\"neopixel_grid\",\"module\":\"neopixel_grid\",\"ok\":true,\"detectable\":false},"
                  "{\"instance\":\"scd40_air_quality\",\"module\":\"scd40_air_quality\",\"ok\":true,\"detectable\":false}]}}\n",
                  resetReason(), (unsigned)ESP.getFreeHeap());
}

void loop() {
    static uint32_t start = micros(), last = micros();
    p2p_transport_loop();
    readCommands();

    // The readable line, 4 times a second: the website's link and the CO2 now.
    // This board's USB port cannot tell the firmware when a computer opens it,
    // so repeating is what makes the link show up in any serial monitor.
    static uint32_t lastLine = 0, lastHello = 0;
    if (millis() - lastLine >= 250) {
        lastLine = millis();
        char page[170]; pageUrl(page, sizeof page);
        if (haveReading) Serial.printf("CO2 Lovable Light: control it at %s · ppm: %.0f\n", page, (float)co2Shown);
        else Serial.printf("CO2 Lovable Light: control it at %s · ppm: warming up\n", page);
    }
    if (millis() - lastHello >= 3000) { lastHello = millis(); sayHello(); }   // the JSON one, with WiFi status

    uint32_t now = micros();
    if (now - last < FRAME_US) { delay(1); return; }
    float dt = (now - last) / 1e6f;
    if (dt > 0.1f) dt = 0.1f;
    last = now;

    readCO2(dt);
    render((now - start) / 1e6f, dt);
    streamState();
}
