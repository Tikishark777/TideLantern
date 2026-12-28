// Everything that is drawn on the two round screens. A screen is drawn once per
// horizontal strip, so these functions must give the same picture every time
// they are called with the same Frame: no clocks or Wi-Fi calls in here.
#pragma once
#include <Adafruit_GFX.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include "model.h"

// Everything a screen needs, gathered before drawing starts.
struct Frame {
  const Settings *s;
  const Conditions *d;
  time_t now = 0;
  uint32_t ms = 0;                    // drives animation; 0 when motion is off
  String zone;                        // time zone label for the clock
  String address;                     // shown for a while after start-up
  time_t dawn = 0, rise = 0, set = 0, dusk = 0;  // today's light
};

static constexpr uint16_t BLACK = 0x0000, WHITE = 0xFFFF, CYAN = 0x75BC, AMBER = 0xFE69, MUTED = 0x7C91,
    GREEN = 0x7E56, BLUE = 0x0B71, DEEP_SEA = 0x0020, SEA_MID = 0x0290, SEA_GLOW = 0x25BA, SAND = 0xF632, RED = 0xF9A6;

struct Palette { uint16_t back, ring, accent, soft, sea, glow; };
inline Palette palette() { return {BLACK, BLUE, CYAN, AMBER, SEA_MID, CYAN}; }
// Colour schemes are applied to finished pixels, so every screen follows them.
inline void tint(uint16_t *px, int count, int scheme) {
  if (scheme == SCHEME_COLOUR) return;
  for (int i = 0; i < count; i++) {
    const uint16_t c = px[i];
    const int light = ((c >> 11) * 5 + ((c >> 5) & 63) * 5 + (c & 31) * 2) >> 3;  // 0..~63
    const int red = min(31, light * 5 / 8);
    if (scheme == SCHEME_AMBER) px[i] = (red << 11) | (min(63, light * 7 / 8) << 5) | (light / 14);
    else px[i] = (red << 11) | ((light / 12) << 5);
  }
}

// ---- Text ----
// Every piece of lettering goes through label(), which keeps it inside a circle
// well clear of the rim: it shrinks the text, then shortens it, until it fits.
static const GFXfont *const FONTS[4] = {&FreeSansBold9pt7b, &FreeSansBold12pt7b, &FreeSansBold18pt7b, &FreeSansBold24pt7b};
static constexpr int CAPS[4] = {13, 17, 25, 33};  // height of a capital letter
static constexpr int DROP[4] = {4, 5, 7, 9};      // room for tails below the line
static constexpr float SAFE = 106.0f;
#ifdef TL_CHECK
void tlBox(int left, int top, int right, int bottom);  // the computer test records every box
#else
inline void tlBox(int, int, int, int) {}
#endif
// Size 0 is the small built-in lettering.
inline void useFont(Adafruit_GFX &t, int size) {
  t.setFont(size ? FONTS[size - 1] : nullptr); t.setTextSize(1); t.setTextWrap(false);
}
inline int textWidth(Adafruit_GFX &t, const String &s, int size) {
  if (!size) return (int)s.length() * 6 - 1;
  int16_t x, y; uint16_t w, h;
  useFont(t, size);
  t.getTextBounds(s, 0, 0, &x, &y, &w, &h);
  return w;
}
inline int roomAt(int cx, int y, int size) {
  const int bottom = y + (size ? CAPS[size - 1] + DROP[size - 1] : 7);
  const float far = max(abs(y - 120), abs(bottom - 120));
  if (far >= SAFE) return 0;
  return max(0, 2 * ((int)sqrtf(SAFE * SAFE - far * far) - abs(cx - 120)));
}
// Centred on cx with the top of its capitals at y.
inline void label(Adafruit_GFX &t, String s, int cx, int y, int size, uint16_t color, int maxWidth = 220) {
  size = constrain(size, 0, 4);
  while (size > 0 && textWidth(t, s, size) > min(maxWidth, roomAt(cx, y, size))) size--;
  const int room = min(maxWidth, roomAt(cx, y, size));
  if (textWidth(t, s, size) > room) {
    while (s.length() && textWidth(t, s + "..", size) > room) s.remove(s.length() - 1);
    s += "..";
    if (textWidth(t, s, size) > room) return;
  }
  const int w = textWidth(t, s, size);
  int16_t x1 = 0, y1 = 0; uint16_t bw, bh;
  useFont(t, size);
  if (size) t.getTextBounds(s, 0, 0, &x1, &y1, &bw, &bh);
  const int left = cx - w / 2;
  t.setTextColor(color);
  t.setCursor(left - x1, size ? y + CAPS[size - 1] : y);
  t.print(s);
  t.setFont(nullptr);
  tlBox(left, y, left + w, y + (size ? CAPS[size - 1] : 7));
}
inline void center(Adafruit_GFX &t, const String &s, int y, int size, uint16_t color, int maxWidth = 220) {
  label(t, s, 120, y, size, color, maxWidth);
}
inline void caption(Adafruit_GFX &t, const String &s, int y, uint16_t color, int x = 120) { label(t, s, x, y, 0, color); }
// Place names can hold accented letters the fonts lack.
inline String plain(const String &s) {
  String out;
  for (unsigned i = 0; i < s.length(); i++) {
    const uint8_t c = s[i];
    if (c >= 32 && c < 127) out += (char)c;
    else if (c >= 0xC0) out += '?';
  }
  return out;
}

// ---- Small pieces ----
inline String clockTime(time_t utc, const Settings &s) {
  struct tm t; localtime_r(&utc, &t);
  char b[16];
  if (s.clock24) snprintf(b, sizeof(b), "%02d:%02d", t.tm_hour, t.tm_min);
  else snprintf(b, sizeof(b), "%d:%02d%s", t.tm_hour % 12 ? t.tm_hour % 12 : 12, t.tm_min, t.tm_hour < 12 ? "a" : "p");
  return b;
}
inline String heightText(float h, const Settings &s) { return String(h, 1) + (s.units ? " m" : " ft"); }
inline String untilText(time_t seconds) {
  const long m = (long)((seconds + 59) / 60);
  return m >= 60 ? String(m / 60) + "h " + String(m % 60) + "m" : String(m) + " min";
}
inline String tempText(float v, const Settings &s) {
  return isnan(v) ? String("--") : String((int)lroundf(v)) + (s.units ? " C" : " F");
}
inline const char *weatherWord(int code) {
  if (code < 0) return "";
  if (code == 0) return "CLEAR";
  if (code <= 2) return "FAIR";
  if (code == 3) return "CLOUDY";
  if (code <= 48) return "FOG";
  if (code <= 57) return "DRIZZLE";
  if (code <= 67) return "RAIN";
  if (code <= 77) return "SNOW";
  if (code <= 82) return "SHOWERS";
  if (code <= 86) return "SNOW";
  return "STORMS";
}
inline void wave(Adafruit_GFX &t, int y, int left, int right, uint16_t color, int amplitude, float shift) {
  int px = left, py = y + lroundf(sinf(left * 0.07f + shift) * amplitude);
  for (int x = left + 3; x <= right; x += 3) {
    const int wy = y + lroundf(sinf(x * 0.07f + shift) * amplitude);
    t.drawLine(px, py, x, wy, color);
    px = x; py = wy;
  }
}
inline float spin(const Frame &f, float periodMs) { return f.ms ? fmodf(f.ms / periodMs, 1.0f) * 2 * PI : 0; }
inline void face(Adafruit_GFX &t, const Palette &p) {
  t.fillScreen(BLACK);
  if (p.back != BLACK) t.fillCircle(120, 120, 115, p.back);
  t.drawCircle(120, 120, 116, p.ring);
}
inline void header(Adafruit_GFX &t, const Frame &f, const char *title, const Palette &p) {
  center(t, title, 30, 1, p.accent);
  String site = plain(f.s->site);
  if (site.length() > 26) site = site.substring(0, 24) + "..";
  caption(t, site, 50, p.soft);
}
inline void arrow(Adafruit_GFX &t, int x, int y, bool up, uint16_t color) {
  if (up) t.fillTriangle(x, y - 8, x - 7, y + 4, x + 7, y + 4, color);
  else t.fillTriangle(x, y + 8, x - 7, y - 4, x + 7, y - 4, color);
}
inline void boat(Adafruit_GFX &t, int x, int y) {
  t.fillTriangle(x - 13, y - 5, x - 6, y + 2, x - 6, y - 5, SAND);
  t.fillRect(x - 6, y - 5, 13, 8, SAND);
  t.fillTriangle(x + 7, y - 5, x + 7, y + 2, x + 14, y - 5, SAND);
  t.drawFastVLine(x, y - 22, 17, WHITE);
  t.fillTriangle(x + 2, y - 21, x + 2, y - 8, x + 12, y - 8, WHITE);
}
inline void drawMoon(Adafruit_GFX &t, int cx, int cy, int r, double phase, bool south) {
  const double edge = cos(phase * 2 * M_PI);
  for (int dy = -r; dy <= r; dy++) {
    const int w = (int)lround(sqrt((double)(r * r - dy * dy)));
    t.drawFastHLine(cx - w, cy + dy, 2 * w + 1, 0x3186);
    int a = phase < 0.5 ? (int)lround(w * edge) : -w, b = phase < 0.5 ? w : (int)lround(-w * edge);
    if (south) { const int swap = a; a = -b; b = -swap; }
    if (b > a) t.drawFastHLine(cx + a, cy + dy, b - a + 1, 0xEF7D);
  }
}
inline bool noTides(Adafruit_GFX &t, const Frame &f, const Palette &p) {
  if (f.d->tideCount >= 2 && nextTide(*f.d, f.now) >= 0) return false;
  center(t, "NO TIDE DATA", 92, 2, AMBER);
  const bool nothing = !f.s->station.length() && !f.s->modelTides;
  center(t, nothing ? "pick a station" : f.d->tideAt ? "for this spot" : "waiting...", 126, 1, WHITE);
  wave(t, 168, 60, 180, p.glow, 4, spin(f, 3000));
  return true;
}

// ---- Tide graph ----
inline void tideCurve(Adafruit_GFX &t, const Frame &f, int x0, int x1, int y0, int y1, const Palette &p, bool filled) {
  float low, high; tideLimits(*f.d, low, high);
  const time_t start = f.now - 6 * 3600;
  int px = 0, py = 0; bool pen = false;
  for (int x = x0; x <= x1; x += 2) {
    const float v = tideHeightAt(*f.d, start + (time_t)(24L * 3600 * (x - x0) / (x1 - x0)));
    if (isnan(v)) { pen = false; continue; }
    const int y = y1 - lroundf((v - low) / (high - low) * (y1 - y0));
    if (filled) t.drawFastVLine(x, y, max(1, y1 - y), p.sea);
    if (pen) t.drawLine(px, py, x, y, p.glow);
    px = x; py = y; pen = true;
  }
  const int nowX = x0 + (x1 - x0) / 4;
  for (int y = y0; y <= y1; y += 6) t.drawFastVLine(nowX, y, 2, AMBER);
  const float level = tideHeightAt(*f.d, f.now);
  if (!isnan(level)) {
    const int y = y1 - lroundf((level - low) / (high - low) * (y1 - y0));
    t.fillCircle(nowX, y, 3, WHITE);
    if (f.ms) t.drawCircle(nowX, y, 4 + (f.ms / 250) % 5, AMBER);
  }
}
inline void viewTides(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette();
  face(t, p);
  header(t, f, f.d->modelled ? "MODEL TIDE" : "TIDES", p);
  if (noTides(t, f, p)) return;
  const TideEvent &e = f.d->tides[nextTide(*f.d, f.now)];
  center(t, String(e.kind == 'H' ? "HIGH " : "LOW ") + clockTime(e.t, *f.s), 64, 2, WHITE);
  center(t, heightText(e.height, *f.s), 89, 2, p.soft);
  tideCurve(t, f, 34, 206, 118, 170, p, true);
  caption(t, "-6h", 174, MUTED, 52);
  caption(t, "NOW", 174, MUTED, 77);
  caption(t, "+18h", 174, MUTED, 184);
  wave(t, 196, 64, 176, p.glow, 3, spin(f, 3000));
  wave(t, 206, 80, 160, p.sea, 2, -spin(f, 4000));
}

// ---- Harbor gauge: the dial fills with the tide ----
inline void viewGauge(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette();
  face(t, p);
  const float level = tideHeightAt(*f.d, f.now);
  const int next = nextTide(*f.d, f.now);
  if (next < 1 || isnan(level)) { header(t, f, "HARBOR", p); noTides(t, f, p); return; }
  float low, high; tideLimits(*f.d, low, high);
  const float full = constrain((level - low) / (high - low), 0.0f, 1.0f);
  const int surface = 196 - lroundf(full * 112);  // between y=196 (lowest) and y=84 (highest)
  const float s = spin(f, 2600);
  for (int x = 8; x <= 232; x++) {
    const int half = (int)sqrtf(max(0.0f, 113.0f * 113.0f - (float)(x - 120) * (x - 120)));
    const int top = max(surface + (int)lroundf(sinf(x * 0.055f + s) * 4), 120 - half);
    if (120 + half > top) t.drawFastVLine(x, top, 120 + half - top, 0x0211);
    const int crest = surface + (int)lroundf(sinf(x * 0.055f + s) * 4);
    if (abs(crest - 120) < half) t.drawFastVLine(x, crest, 2, p.glow);
  }
  const int bx = 176, by = surface + (int)lroundf(sinf(bx * 0.055f + s) * 4);
  if (abs(by - 120) < 66) boat(t, bx, by);
  if (f.ms) for (int i = 0; i < 4; i++) {  // bubbles
    const int y = 208 - (int)((f.ms / 45 + i * 37) % 120);
    if (y > surface + 10) t.drawCircle(56 + i * 17, y, 1 + i % 2, p.glow);
  }
  header(t, f, f.d->modelled ? "MODEL TIDE" : "HARBOR", p);
  const TideEvent &e = f.d->tides[next];
  const bool rising = e.kind == 'H';
  center(t, heightText(level, *f.s), 66, 3, WHITE);
  const char *word = rising ? "RISING" : "FALLING";
  const int bob = f.ms ? (int)((f.ms / 400) % 2) * (rising ? -3 : 3) : 0;
  arrow(t, 120 - textWidth(t, word, 1) / 2 - 16, 132 + bob, rising, p.soft);
  center(t, word, 126, 1, p.soft);
  center(t, String(rising ? "High in " : "Low in ") + untilText(e.t - f.now), 154, 2, WHITE);
  center(t, clockTime(e.t, *f.s) + "  " + heightText(e.height, *f.s), 182, 1, p.accent);
}

// ---- The week's lowest daylight tides ----
inline void crab(Adafruit_GFX &t, int x, int y, int step) {
  t.fillRoundRect(x - 7, y - 4, 15, 8, 4, RED);
  for (int side = -1; side <= 1; side += 2) {
    t.drawLine(x + side * 6, y - 1, x + side * 11, y - 6, RED);
    t.fillCircle(x + side * 11, y - 7, 2, RED);
    for (int leg = 0; leg < 2; leg++)
      t.drawLine(x + side * 5, y + 2, x + side * (10 + leg * 2), y + 5 + ((step + leg) & 1) * 2, RED);
    t.drawPixel(x + side * 2, y - 6, WHITE);
  }
}
inline void viewLows(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette();
  face(t, p);
  header(t, f, f.d->modelled ? "MODEL LOWS" : "LOW TIDES", p);
  int best[3] = {-1, -1, -1};
  for (int i = 0; i < f.d->tideCount; i++) {
    const TideEvent &e = f.d->tides[i];
    if (e.kind != 'L' || e.t < f.now || e.t > f.now + 7L * 86400) continue;
    // Only lows you can actually walk out to see.
    if (sunAltitude(e.t, f.s->lat, f.s->lon) < -6) continue;
    for (int k = 0; k < 3; k++)
      if (best[k] < 0 || e.height < f.d->tides[best[k]].height) {
        for (int j = 2; j > k; j--) best[j] = best[j - 1];
        best[k] = i;
        break;
      }
  }
  if (best[0] < 0) {
    center(t, "NONE IN", 92, 2, AMBER);
    center(t, "DAYLIGHT", 120, 2, AMBER);
  }
  static const char *const DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  for (int k = 0; k < 3 && best[k] >= 0; k++) {
    const TideEvent &e = f.d->tides[best[k]];
    struct tm day; time_t when = e.t; localtime_r(&when, &day);
    const int y = 66 + k * 40;
    center(t, String(DAYS[day.tm_wday]) + " " + clockTime(e.t, *f.s), y, k ? 1 : 2, k ? WHITE : p.soft);
    center(t, heightText(e.height, *f.s), y + (k ? 18 : 22), 1, k ? p.accent : WHITE);
  }
  const int walk = f.ms ? (int)((f.ms / 110) % 200) : 50;
  const int cx = 70 + (walk < 100 ? walk : 200 - walk);
  t.drawFastHLine(48, 204, 144, SAND);
  crab(t, cx, 196, f.ms / 220);
}

// ---- Moon and tide strength ----
inline void viewMoon(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette();
  face(t, p);
  const double phase = moonPhase(f.now);
  static const uint8_t STARS[][2] = {{48, 78}, {66, 58}, {58, 112}, {182, 62}, {196, 92}, {174, 118}, {40, 138}, {200, 136}, {82, 40}, {164, 36}};
  for (int i = 0; i < 10; i++) {
    const bool bright = f.ms && (f.ms / 400 + i * 3) % 7 == 0;
    t.fillCircle(STARS[i][0], STARS[i][1], bright ? 2 : 1, bright ? WHITE : MUTED);
  }
  center(t, moonName(phase), 26, 1, p.accent);
  drawMoon(t, 120, 90, 38, phase, f.s->lat < 0);
  const bool big = biggerTides(phase);
  center(t, big ? "BIGGER TIDES" : "SMALLER TIDES", 136, 2, big ? p.soft : WHITE);
  const int days = daysToPhase(phase, big ? 0.25 : 0.0);  // until the pattern turns
  center(t, String(big ? "Smallest in " : "Biggest in ") + days + (days == 1 ? " day" : " days"), 162, 1, MUTED);
  // Today's swing, from the next four turns of the tide.
  const int first = nextTide(*f.d, f.now);
  if (first >= 0) {
    float low = 1e6f, high = -1e6f;
    for (int i = first; i < first + 4 && i < f.d->tideCount; i++) {
      low = min(low, f.d->tides[i].height); high = max(high, f.d->tides[i].height);
    }
    if (high > low) center(t, "Range " + heightText(high - low, *f.s), 188, 1, p.accent);
  }
}

// ---- Daylight ----
inline void viewDaylight(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette();
  face(t, p);
  const bool up = sunAltitude(f.now, f.s->lat, f.s->lon) > -0.833;
  center(t, "DAYLIGHT", 26, 1, p.accent);
  for (int i = 0; i <= 36; i++) {
    const float a = PI + i * PI / 36;
    t.drawPixel(120 + lroundf(62 * cosf(a)), 112 + lroundf(62 * sinf(a)), MUTED);
  }
  if (up && f.set && f.rise) {
    const float fraction = constrain(float(f.now - f.rise) / float(f.set - f.rise), 0.0f, 1.0f);
    const int x = 120 + lroundf(62 * cosf(PI + fraction * PI)), y = 112 + lroundf(62 * sinf(PI + fraction * PI));
    for (int i = 0; i < 8; i++) {
      const float r = i * PI / 4 + (f.ms && (f.ms / 500) % 2 ? PI / 8 : 0);
      t.drawLine(x + lroundf(11 * cosf(r)), y + lroundf(11 * sinf(r)), x + lroundf(15 * cosf(r)), y + lroundf(15 * sinf(r)), AMBER);
    }
    t.fillCircle(x, y, 8, AMBER);
  } else {
    drawMoon(t, 120, 72, 14, moonPhase(f.now), f.s->lat < 0);
  }
  t.drawFastHLine(30, 112, 180, p.glow);
  for (int i = 0; i < 3; i++) wave(t, 117 + i * 4, 68 + i * 16, 172 - i * 16, p.sea, 1, spin(f, 2500) * (i % 2 ? -1 : 1));
  auto row = [&](const char *name, time_t when, int y, uint16_t color) {
    label(t, name, 84, y + 4, 0, MUTED);
    label(t, when ? clockTime(when, *f.s) : String("--"), 152, y, 1, color);
  };
  row("FIRST LIGHT", f.dawn, 134, p.accent);
  row("SUNRISE", f.rise, 152, WHITE);
  row("SUNSET", f.set, 170, WHITE);
  row("LAST LIGHT", f.dusk, 188, p.accent);
}

// ---- Barometer ----
inline void viewBaro(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette();
  face(t, p);
  header(t, f, "PRESSURE", p);
  const float hpa = f.d->pressure;
  if (isnan(hpa)) { center(t, "WAITING...", 108, 2, AMBER); return; }
  // Dial from 970 to 1050 hPa across the top of the screen.
  for (int i = 0; i <= 16; i++) {
    const float a = PI + i * PI / 16;
    const int r0 = i % 4 ? 70 : 66;
    t.drawLine(120 + lroundf(r0 * cosf(a)), 132 + lroundf(r0 * sinf(a)), 120 + lroundf(76 * cosf(a)), 132 + lroundf(76 * sinf(a)), i % 4 ? MUTED : p.accent);
  }
  const float a = PI + constrain((hpa - 970) / 80.0f, 0.0f, 1.0f) * PI + (f.ms ? sinf(spin(f, 1800)) * 0.012f : 0);
  for (int k = -2; k <= 2; k++)
    t.drawLine(120 + k, 132, 120 + lroundf(60 * cosf(a)), 132 + lroundf(60 * sinf(a)), p.soft);
  t.fillCircle(120, 132, 6, WHITE);
  center(t, f.s->units ? String((int)lroundf(hpa)) + " hPa" : String(hpa * 0.02953f, 2) + " in", 146, 2, WHITE);
  const float change = f.d->pressureChange;
  const char *word = isnan(change) ? "" : change > 1 ? "RISING" : change < -1 ? "FALLING" : "STEADY";
  center(t, word, 176, 2, isnan(change) || fabsf(change) <= 1 ? p.accent : change > 0 ? GREEN : AMBER);
  if (!isnan(change)) caption(t, change < -3 ? "weather changing" : "past 3 hours", 202, MUTED);
}

// ---- Marine conditions ----
inline void viewMarine(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette();
  const Conditions &d = *f.d;
  face(t, p);
  header(t, f, "WIND & SEA", p);
  // An arrow on the rim shows where the wind is blowing towards.
  if (!isnan(d.windDegrees)) {
    const float a = (d.windDegrees + 90) * DEG_TO_RAD + sinf(spin(f, 1500)) * 0.03f;
    const float c = cosf(a), s = sinf(a);
    t.fillTriangle(120 + lroundf(111 * c), 120 + lroundf(111 * s), 120 + lroundf(96 * c - 8 * s), 120 + lroundf(96 * s + 8 * c),
                   120 + lroundf(96 * c + 8 * s), 120 + lroundf(96 * s - 8 * c), p.soft);
  }
  center(t, isnan(d.windKn) ? String("-- kn") : String((int)lroundf(d.windKn)) + " kn", 64, 3, WHITE);
  static const char *const POINTS[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  String from = isnan(d.windDegrees) ? String("") : String("From ") + POINTS[((int)lroundf(d.windDegrees / 45)) % 8];
  if (!isnan(d.gustKn)) from += String("   gusts ") + (int)lroundf(d.gustKn);
  center(t, from, 99, 1, p.soft);
  center(t, isnan(d.waveHeight) ? String("Waves --") : "Waves " + heightText(d.waveHeight, *f.s), 124, 2, p.accent);
  center(t, "Sea " + tempText(d.seaTemp, *f.s), 150, 1, WHITE);
  // The sea on screen grows with the forecast wave height.
  const float metres = isnan(d.waveHeight) ? 0.3f : (f.s->units ? d.waveHeight : d.waveHeight * 0.3048f);
  const int amp = constrain((int)lroundf(2 + metres * 4), 2, 10);
  wave(t, 184, 40, 200, p.glow, amp, spin(f, 2200));
  wave(t, 198, 58, 182, p.sea, amp * 2 / 3 + 1, -spin(f, 3100));
  wave(t, 210, 80, 160, p.sea, 2, spin(f, 4000));
}

// ---- Air and sea temperature ----
inline void thermometer(Adafruit_GFX &t, int x, float celsius, uint16_t color) {
  const float level = isnan(celsius) ? 0 : constrain((celsius + 10) / 45.0f, 0.0f, 1.0f);
  t.drawRoundRect(x - 6, 78, 13, 78, 6, MUTED);
  t.fillCircle(x, 160, 11, color);
  t.fillRect(x - 3, 154 - lroundf(level * 70), 7, lroundf(level * 70) + 2, color);
}
inline void viewTemps(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette();
  const Conditions &d = *f.d;
  face(t, p);
  header(t, f, "AIR / SEA", p);
  auto toC = [&](float v) { return f.s->units ? v : (v - 32) / 1.8f; };
  thermometer(t, 78, toC(d.airTemp), AMBER);
  thermometer(t, 162, toC(d.seaTemp), SEA_GLOW);
  auto value = [&](float v, int x, const char *name) {
    label(t, tempText(v, *f.s), x, 178, 2, WHITE, 74);
    label(t, name, x, 202, 0, p.soft);
  };
  value(d.airTemp, 82, "AIR");
  value(d.seaTemp, 160, "SEA");
  wave(t, 214, 92, 148, p.glow, 2, spin(f, 3000));
}

inline void drawRight(Adafruit_GFX &t, int view, const Frame &f) {
  switch (view) {
    case VIEW_MARINE: viewMarine(t, f); break;
    case VIEW_GAUGE: viewGauge(t, f); break;
    case VIEW_TEMPS: viewTemps(t, f); break;
    case VIEW_LOWS: viewLows(t, f); break;
    case VIEW_MOON: viewMoon(t, f); break;
    case VIEW_DAYLIGHT: viewDaylight(t, f); break;
    case VIEW_BARO: viewBaro(t, f); break;
    default: viewTides(t, f); break;
  }
}

// ---- Left screen: the clock ----
// Rounded segment digits at any size.
inline void bigDigit(Adafruit_GFX &t, int x, int y, int d, uint16_t color, int w, int h, int k) {
  static const uint8_t SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
  const int half = h / 2, r = k / 2 - 1;
  const uint8_t m = SEG[d];
  auto bar = [&](int bx, int by, int bw, int bh) { t.fillRoundRect(bx, by, bw, bh, r, color); };
  if (m & 0x01) bar(x + 3, y, w - 6, k);
  if (m & 0x02) bar(x + w - k, y + 3, k, half - 3);
  if (m & 0x04) bar(x + w - k, y + half, k, half - 3);
  if (m & 0x08) bar(x + 3, y + h - k, w - 6, k);
  if (m & 0x10) bar(x, y + half, k, half - 3);
  if (m & 0x20) bar(x, y + 3, k, half - 3);
  if (m & 0x40) bar(x + 3, y + half - k / 2, w - 6, k);
}
inline struct tm localNow(const Frame &f) {
  struct tm now; time_t when = f.now; localtime_r(&when, &now);
  return now;
}
// The digital time, centred. A shadow keeps it readable over scenery.
inline void digits(Adafruit_GFX &t, const Frame &f, int y, int w, int h, int k, uint16_t color, uint16_t dots, bool shadow = false) {
  const struct tm now = localNow(f);
  const Settings &s = *f.s;
  const int hour = s.clock24 ? now.tm_hour : (now.tm_hour % 12 ? now.tm_hour % 12 : 12);
  const bool two = hour >= 10 || s.clock24 || s.leadingZero;
  const int gap = w / 7 + 1, colon = k + 2 * gap;
  const int width = (two ? 2 : 1) * w + (two ? gap : 0) + colon + 2 * w + gap;
  for (int pass = shadow ? 0 : 1; pass < 2; pass++) {
    const int off = pass ? 0 : 3;
    const uint16_t ink = pass ? color : 0x0000, dot = pass ? dots : 0x0000;
    int x = 120 - width / 2 + off;
    if (two) { bigDigit(t, x, y + off, hour / 10, ink, w, h, k); x += w + gap; }
    bigDigit(t, x, y + off, hour % 10, ink, w, h, k); x += w;
    t.fillCircle(x + colon / 2, y + off + h * 3 / 10, k / 2, dot);
    t.fillCircle(x + colon / 2, y + off + h * 7 / 10, k / 2, dot);
    x += colon;
    bigDigit(t, x, y + off, now.tm_min / 10, ink, w, h, k); x += w + gap;
    bigDigit(t, x, y + off, now.tm_min % 10, ink, w, h, k);
  }
  tlBox(120 - width / 2, y, 120 + width / 2, y + h);
}
inline String dateText(const Frame &f, bool shortForm) {
  static const char *const DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char *const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const struct tm now = localNow(f);
  const int y = now.tm_year + 1900, m = now.tm_mon + 1, d = now.tm_mday;
  char b[40];
  if (f.s->dateStyle == 1) snprintf(b, sizeof(b), "%02d/%02d/%04d", m, d, y);
  else if (f.s->dateStyle == 2) snprintf(b, sizeof(b), "%02d/%02d/%04d", d, m, y);
  else if (f.s->dateStyle == 3) snprintf(b, sizeof(b), "%04d-%02d-%02d", y, m, d);
  else snprintf(b, sizeof(b), "%s %d", MONTHS[now.tm_mon], d);
  return shortForm && f.s->dateStyle ? String(b) : String(DAYS[now.tm_wday]) + (f.s->dateStyle ? " " : ", ") + b;
}
inline String zoneLine(const Frame &f) {
  if (f.s->clock24) return f.zone;
  return String(localNow(f).tm_hour < 12 ? "AM" : "PM") + (f.zone.length() ? "  " + f.zone : String(""));
}
inline String weatherLine(const Frame &f) {
  if (!f.s->clockWeather || isnan(f.d->airTemp)) return "";
  return tempText(f.d->airTemp, *f.s) + "  " + weatherWord(f.d->weatherCode);
}
inline String nextTideLine(const Frame &f) {
  const int i = nextTide(*f.d, f.now);
  if (i < 0) return "";
  return String(f.d->tides[i].kind == 'H' ? "High " : "Low ") + clockTime(f.d->tides[i].t, *f.s);
}
// Where the tide is between its lowest and highest, 0..1.
inline float tideFill(const Frame &f, time_t when) {
  const float v = tideHeightAt(*f.d, when);
  if (isnan(v)) return -1;
  float low, high; tideLimits(*f.d, low, high);
  return constrain((v - low) / (high - low), 0.0f, 1.0f);
}
inline uint16_t rgb(int r, int g, int b) { return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3); }
inline uint16_t blend(const int *a, const int *b, float f) {
  return rgb(a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f);
}

// ---- Face 1: a harbor that follows the real sky, weather and tide ----
inline void cloud(Adafruit_GFX &t, int x, int y, uint16_t color) {
  t.fillCircle(x, y, 8, color); t.fillCircle(x + 10, y - 4, 10, color); t.fillCircle(x + 21, y, 7, color);
  t.fillRect(x, y, 22, 8, color);
}
inline void faceHarbor(Adafruit_GFX &t, const Frame &f) {
  const float sun = sunAltitude(f.now, f.s->lat, f.s->lon);
  const int code = f.d->weatherCode;
  const bool grey = code == 3 || code >= 45;
  static const int NIGHT_TOP[] = {4, 8, 28}, NIGHT_LOW[] = {16, 34, 70}, DUSK_TOP[] = {36, 30, 84}, DUSK_LOW[] = {214, 104, 60},
                   DAY_TOP[] = {24, 92, 168}, DAY_LOW[] = {92, 164, 214}, GREY_TOP[] = {58, 72, 88}, GREY_LOW[] = {112, 128, 142};
  const int *top = NIGHT_TOP, *bottom = NIGHT_LOW;
  if (sun > 7) { top = grey ? GREY_TOP : DAY_TOP; bottom = grey ? GREY_LOW : DAY_LOW; }
  else if (sun > -7) { top = DUSK_TOP; bottom = grey ? GREY_LOW : DUSK_LOW; }
  t.fillScreen(BLACK);
  for (int y = 0; y < 240; y++) {
    const int half = (int)sqrtf(max(0.0f, 14160.0f - (y - 120) * (y - 120)));
    if (half) t.drawFastHLine(120 - half, y, 2 * half, blend(top, bottom, constrain(y / 175.0f, 0.0f, 1.0f)));
  }
  const bool night = sun < -4;
  if (night && !grey) {
    static const uint8_t STARS[][2] = {{58, 36}, {90, 22}, {150, 30}, {186, 44}, {32, 76}, {208, 80}, {26, 112}, {212, 118}, {118, 16}, {170, 20}};
    for (int i = 0; i < 10; i++) {
      const bool bright = f.ms && (f.ms / 500 + i * 3) % 7 == 0;
      t.fillCircle(STARS[i][0], STARS[i][1], bright ? 2 : 1, bright ? WHITE : MUTED);
    }
  }
  // Sun by day, moon by night, crossing the top of the sky.
  if (night) drawMoon(t, 178, 40, 10, moonPhase(f.now), f.s->lat < 0);
  else {
    float along = 0.5f;
    if (f.rise && f.set > f.rise) along = constrain(float(f.now - f.rise) / float(f.set - f.rise), 0.0f, 1.0f);
    const int x = 52 + along * 136, y = 46 - sinf(along * PI) * 22;
    t.fillCircle(x, y, 10, sun < 7 ? rgb(255, 176, 92) : rgb(255, 224, 110));
  }
  if (code >= 2) {
    const int drift = f.ms ? (int)((f.ms / 400) % 280) : 90;
    const uint16_t c = night ? rgb(52, 64, 88) : grey ? rgb(168, 180, 192) : rgb(214, 228, 240);
    cloud(t, (drift + 40) % 280 - 30, 32, c);
    if (grey) { cloud(t, (drift + 190) % 280 - 30, 42, c); cloud(t, (drift + 115) % 280 - 30, 22, c); }
  }
  const bool rain = (code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code >= 95;
  const bool snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
  if (rain || snow)
    for (int i = 0; i < 26; i++) {
      const int x = 24 + (i * 47) % 192, y = 36 + (int)((i * 61 + (f.ms ? f.ms / (snow ? 90 : 14) : 0)) % 140);
      if (snow) t.drawPixel(x + (y / 9) % 3, y, WHITE); else t.drawLine(x, y, x - 2, y + 6, rgb(170, 200, 230));
    }
  // Lighthouse on its rock. The sea climbs it as the tide comes in.
  if (night) {  // the sweeping beam
    const float a = f.ms ? sinf(f.ms / 1400.0f) : 0.6f;
    const int reach = (int)(a * 70);
    if (abs(reach) > 8) t.fillTriangle(42, 128, 42 + reach, 118, 42 + reach, 136, rgb(120, 110, 60));
  }
  t.fillTriangle(16, 184, 44, 158, 74, 184, rgb(44, 48, 56));
  t.fillTriangle(36, 134, 48, 134, 52, 166, rgb(232, 228, 214));
  t.fillTriangle(36, 134, 32, 166, 52, 166, rgb(232, 228, 214));
  t.fillRect(35, 145, 15, 7, rgb(190, 70, 60));
  t.fillRect(37, 124, 11, 10, night ? rgb(255, 228, 140) : rgb(70, 90, 110));
  t.fillTriangle(34, 124, 42, 116, 50, 124, rgb(190, 70, 60));
  // The sea: higher on screen when the tide is higher.
  float fill = tideFill(f, f.now);
  if (fill < 0) fill = 0.5f;
  const int surface = 180 - (int)lroundf(fill * 28);
  const float phase = spin(f, 2600);
  for (int x = 4; x <= 236; x++) {
    const int half = (int)sqrtf(max(0.0f, 14160.0f - (float)(x - 120) * (x - 120)));
    const int crest = surface + (int)lroundf(sinf(x * 0.07f + phase) * 3);
    const int bed = 120 + half;
    if (bed > crest) t.drawFastVLine(x, crest, bed - crest, night ? rgb(6, 34, 62) : rgb(10, 66, 108));
    if (abs(crest - 120) < half) t.drawFastVLine(x, crest, 2, night ? rgb(60, 120, 160) : rgb(130, 210, 230));
  }
  boat(t, 194, surface + (int)lroundf(sinf(194 * 0.07f + phase) * 3));

  digits(t, f, 58, 34, 56, 8, WHITE, AMBER, true);
  label(t, dateText(f, false), 121, 123, 1, BLACK);
  label(t, dateText(f, false), 120, 122, 1, WHITE);
  if (!f.address.length()) {
    center(t, nextTideLine(f), 186, 1, WHITE);
    center(t, weatherLine(f), 204, 0, CYAN);
  }
  const String zone = zoneLine(f);
  if (zone.length()) center(t, zone, 44, 0, WHITE);
}

// ---- Face 2: the next twelve hours of tide around the rim ----
inline void faceTideDial(Adafruit_GFX &t, const Frame &f) {
  t.fillScreen(BLACK);
  const struct tm now = localNow(f);
  const int minuteOnDial = (now.tm_hour % 12) * 60 + now.tm_min;
  for (int step = 0; step < 720; step++) {  // one step per minute of the dial
    const int ahead = (step - minuteOnDial + 720) % 720;
    if (ahead > 705) continue;  // a gap just behind the hand marks "now"
    const time_t when = f.now + ahead * 60L;
    const float fill = tideFill(f, when);
    if (fill < 0) continue;
    const bool rising = tideHeightAt(*f.d, when + 600) > tideHeightAt(*f.d, when);
    const float a = step * PI / 360 - PI / 2, c = cosf(a), sn = sinf(a);
    const float inner = 112 - fill * 14;
    t.drawLine(120 + lroundf(inner * c), 120 + lroundf(inner * sn), 120 + lroundf(117 * c), 120 + lroundf(117 * sn),
               rising ? rgb(24, 150, 190) : rgb(14, 82, 130));
  }
  for (int h = 0; h < 12; h++) {
    const float a = h * PI / 6;
    t.fillCircle(120 + lroundf(115 * cosf(a)), 120 + lroundf(115 * sinf(a)), h % 3 ? 1 : 2, WHITE);
  }
  // Mark when high and low water happen.
  for (int i = 0; i < f.d->tideCount; i++) {
    const TideEvent &e = f.d->tides[i];
    if (e.t < f.now || e.t > f.now + 700 * 60L) continue;
    const struct tm when = [&]() { struct tm v; time_t x = e.t; localtime_r(&x, &v); return v; }();
    const float a = ((when.tm_hour % 12) * 60 + when.tm_min) * PI / 360 - PI / 2;
    const int x = 120 + lroundf(94 * cosf(a)), y = 120 + lroundf(94 * sinf(a));
    t.fillCircle(x, y, 7, e.kind == 'H' ? AMBER : SEA_GLOW);
    label(t, e.kind == 'H' ? "H" : "L", x + 1, y - 3, 0, BLACK);
  }
  const float a = minuteOnDial * PI / 360 - PI / 2;
  t.fillTriangle(120 + lroundf(100 * cosf(a)), 120 + lroundf(100 * sinf(a)), 120 + lroundf(117 * cosf(a - 0.06f)), 120 + lroundf(117 * sinf(a - 0.06f)),
                 120 + lroundf(117 * cosf(a + 0.06f)), 120 + lroundf(117 * sinf(a + 0.06f)), WHITE);
  center(t, weatherLine(f), 56, 0, AMBER, 120);
  center(t, dateText(f, true), 69, 0, MUTED, 130);
  digits(t, f, 84, 27, 46, 7, WHITE, CYAN);
  center(t, zoneLine(f), 137, 0, CYAN, 120);
  if (f.address.length()) return;
  const int next = nextTide(*f.d, f.now);
  if (next >= 0) {
    center(t, String(f.d->tides[next].kind == 'H' ? "High in" : "Low in"), 151, 0, MUTED);
    center(t, untilText(f.d->tides[next].t - f.now), 163, 2, WHITE, 120);
  }
}

// ---- Face 3: a brass ship's clock with a tide hand ----
inline void hand(Adafruit_GFX &t, float a, int length, int width, uint16_t color) {
  const float c = cosf(a - PI / 2), s = sinf(a - PI / 2);
  t.fillTriangle(120 + lroundf(length * c), 120 + lroundf(length * s), 120 + lroundf(-width * s - 10 * c), 120 + lroundf(width * c - 10 * s),
                 120 + lroundf(width * s - 10 * c), 120 + lroundf(-width * c - 10 * s), color);
}
inline void faceShip(Adafruit_GFX &t, const Frame &f) {
  const uint16_t brass = rgb(196, 160, 90), brassDark = rgb(110, 86, 44);
  // The amber and night colours get a dark dial, so it does not glare.
  const bool dark = f.s->scheme != SCHEME_COLOUR;
  const uint16_t ivory = dark ? BLACK : rgb(238, 232, 212), ink = dark ? rgb(230, 230, 230) : rgb(28, 36, 48);
  t.fillScreen(brassDark);
  t.fillCircle(120, 120, 117, brass);
  t.fillCircle(120, 120, 111, ivory);
  t.drawCircle(120, 120, 114, brassDark);
  for (int i = 0; i < 60; i++) {
    const float a = i * PI / 30;
    const int in = i % 5 ? 106 : 102;
    t.drawLine(120 + lroundf(in * cosf(a)), 120 + lroundf(in * sinf(a)), 120 + lroundf(109 * cosf(a)), 120 + lroundf(109 * sinf(a)), i % 5 ? brassDark : ink);
  }
  static const char *const ROMAN[] = {"XII", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X", "XI"};
  for (int h = 0; h < 12; h++) {
    const float a = h * PI / 6 - PI / 2;
    label(t, ROMAN[h], 120 + lroundf(88 * cosf(a)), 114 + lroundf(88 * sinf(a)), h % 3 ? 0 : 1, ink);
  }
  center(t, dateText(f, true), 62, 0, ink, 110);
  center(t, weatherLine(f), 76, 0, dark ? brass : brassDark, 120);
  // Tide dial: high water at the top, low at the bottom, turning with the clock.
  const int cx = 120, cy = 164, r = 27;
  t.drawCircle(cx, cy, r, brass); t.drawCircle(cx, cy, r - 1, brass);
  label(t, "HIGH", cx, cy - r + 5, 0, ink);
  label(t, "LOW", cx, cy + r - 11, 0, ink);
  const int next = nextTide(*f.d, f.now);
  if (next > 0) {
    const TideEvent &from = f.d->tides[next - 1], &to = f.d->tides[next];
    const float done = constrain(float(f.now - from.t) / float(to.t - from.t), 0.0f, 1.0f);
    const float a = (to.kind == 'L' ? done : 1 + done) * PI - PI / 2;
    t.drawLine(cx, cy, cx + lroundf((r - 5) * cosf(a)), cy + lroundf((r - 5) * sinf(a)), RED);
    t.drawLine(cx + 1, cy, cx + 1 + lroundf((r - 5) * cosf(a)), cy + lroundf((r - 5) * sinf(a)), RED);
    t.fillCircle(cx, cy, 3, RED);
  }
  const struct tm now = localNow(f);
  hand(t, (now.tm_hour % 12 + now.tm_min / 60.0f) * PI / 6, 54, 5, ink);
  hand(t, (now.tm_min + now.tm_sec / 60.0f) * PI / 30, 80, 4, ink);
  if (f.s->seconds) {
    const float a = now.tm_sec * PI / 30 - PI / 2;
    t.drawLine(120 - lroundf(16 * cosf(a)), 120 - lroundf(16 * sinf(a)), 120 + lroundf(98 * cosf(a)), 120 + lroundf(98 * sinf(a)), RED);
  }
  t.fillCircle(120, 120, 6, brass); t.fillCircle(120, 120, 2, ink);
}

// ---- Face 4: just the facts, large ----
inline void faceSimple(Adafruit_GFX &t, const Frame &f) {
  face(t, palette());
  center(t, weatherLine(f), 40, 1, AMBER);
  digits(t, f, 68, 36, 62, 9, WHITE, CYAN);
  center(t, zoneLine(f), 139, 0, CYAN);
  center(t, dateText(f, false), 156, 2, WHITE, 180);
  if (!f.address.length()) center(t, nextTideLine(f), 188, 1, MUTED);
}

inline void drawClock(Adafruit_GFX &t, const Frame &f) {
  if (f.now < 1700000000) {
    face(t, palette());
    center(t, "SYNCING TIME", 106, 2, WHITE);
  } else {
    switch (f.s->clockFace) {
      case FACE_DIAL: faceTideDial(t, f); break;
      case FACE_SHIP: faceShip(t, f); break;
      case FACE_SIMPLE: faceSimple(t, f); break;
      default: faceHarbor(t, f); break;
    }
    // The dial and ship faces keep running seconds of their own.
    if (f.s->seconds && f.s->clockFace != FACE_SHIP && f.s->clockFace != FACE_DIAL) {
      const float a = localNow(f).tm_sec * PI / 30 - PI / 2;
      t.fillCircle(120 + lroundf(112 * cosf(a)), 120 + lroundf(112 * sinf(a)), 3, WHITE);
    }
  }
  if (f.address.length()) {
    t.fillRoundRect(62, 176, 116, 32, 6, BLACK);
    center(t, "SETTINGS PAGE", 181, 0, CYAN);
    center(t, f.address, 195, 0, WHITE);
  }
}

inline void drawSetup(Adafruit_GFX &t, const String &password) {
  face(t, palette());
  center(t, "SETUP WI-FI", 36, 1, AMBER);
  center(t, "TideLantern-Setup", 68, 1, WHITE);
  center(t, "PASSWORD", 100, 1, MUTED);
  center(t, password, 122, 3, WHITE);
  center(t, "then open", 162, 1, MUTED);
  center(t, "192.168.4.1", 184, 1, AMBER);
}
inline void drawMessage(Adafruit_GFX &t, const char *top, const char *bottom) {
  face(t, palette());
  center(t, top, 92, 2, WHITE);
  center(t, bottom, 124, 2, CYAN);
}
