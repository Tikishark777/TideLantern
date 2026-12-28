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
inline Palette palette(int theme) {
  if (theme == THEME_COASTAL) return {DEEP_SEA, SEA_GLOW, CYAN, SAND, SEA_MID, SEA_GLOW};
  if (theme == THEME_MINIMAL) return {BLACK, 0x39E7, WHITE, MUTED, 0x2124, MUTED};
  return {BLACK, BLUE, CYAN, AMBER, SEA_MID, CYAN};
}

// ---- Text ----
static const GFXfont *const FONTS[4] = {&FreeSansBold9pt7b, &FreeSansBold12pt7b, &FreeSansBold18pt7b, &FreeSansBold24pt7b};
static constexpr int CAPS[4] = {13, 17, 25, 33};  // height of a capital letter
inline int safeTextWidth(int y, int h) {
  const int far = max(abs(y - 120), abs(y + h - 120));
  return far >= 108 ? 0 : 2 * (int)sqrtf(108.0f * 108.0f - (float)far * far);
}
inline int textWidth(Adafruit_GFX &t, const String &s, int size) {
  int16_t x, y; uint16_t w, h;
  t.setFont(FONTS[size - 1]); t.setTextSize(1); t.setTextWrap(false);
  t.getTextBounds(s, 0, 0, &x, &y, &w, &h);
  return w;
}
// Centred text whose top is at y. Shrinks, then shortens, to stay on the glass.
inline void center(Adafruit_GFX &t, String s, int y, int size, uint16_t color, int maxWidth = 200) {
  size = constrain(size, 1, 4);
  while (size > 1 && textWidth(t, s, size) > min(maxWidth, safeTextWidth(y, CAPS[size - 1]))) size--;
  const int room = min(maxWidth, safeTextWidth(y, CAPS[size - 1]));
  if (textWidth(t, s, size) > room) {
    while (s.length() > 1 && textWidth(t, s + "...", size) > room) s.remove(s.length() - 1);
    s += "...";
  }
  const int w = textWidth(t, s, size);
  t.setTextColor(color);
  t.setCursor((240 - w) / 2, y + CAPS[size - 1]);
  t.print(s);
  t.setFont(nullptr);
}
// The small built-in lettering, for captions.
inline void caption(Adafruit_GFX &t, const String &s, int y, uint16_t color, int x = 120) {
  t.setFont(nullptr); t.setTextSize(1); t.setTextColor(color); t.setTextWrap(false);
  t.setCursor(x - (int)s.length() * 3, y);
  t.print(s);
}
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
  const Palette p = palette(f.s->rightTheme);
  face(t, p);
  header(t, f, f.d->modelled ? "MODEL TIDE" : "TIDES", p);
  if (noTides(t, f, p)) return;
  const TideEvent &e = f.d->tides[nextTide(*f.d, f.now)];
  center(t, String(e.kind == 'H' ? "HIGH " : "LOW ") + clockTime(e.t, *f.s), 64, 2, WHITE);
  center(t, heightText(e.height, *f.s), 89, 2, p.soft);
  tideCurve(t, f, 34, 206, 118, 170, p, f.s->rightTheme != THEME_MINIMAL);
  caption(t, "-6h       NOW            +18h", 177, MUTED);
  if (f.s->rightTheme == THEME_MINIMAL) return;
  wave(t, 196, 64, 176, p.glow, 3, spin(f, 3000));
  wave(t, 206, 80, 160, p.sea, 2, -spin(f, 4000));
}

// ---- Harbor gauge: the dial fills with the tide ----
inline void viewGauge(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette(f.s->rightTheme);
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
    if (120 + half > top) t.drawFastVLine(x, top, 120 + half - top, f.s->rightTheme == THEME_MINIMAL ? 0x18E3 : 0x0211);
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
  const Palette p = palette(f.s->rightTheme);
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
  const Palette p = palette(f.s->rightTheme);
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
  const Palette p = palette(f.s->rightTheme);
  face(t, p);
  const bool up = sunAltitude(f.now, f.s->lat, f.s->lon) > -0.833;
  center(t, "DAYLIGHT", 26, 1, p.accent);
  for (int i = 0; i <= 36; i++) {
    const float a = PI + i * PI / 36;
    t.drawPixel(120 + lroundf(68 * cosf(a)), 122 + lroundf(68 * sinf(a)), MUTED);
  }
  if (up && f.set && f.rise) {
    const float fraction = constrain(float(f.now - f.rise) / float(f.set - f.rise), 0.0f, 1.0f);
    const int x = 120 + lroundf(68 * cosf(PI + fraction * PI)), y = 122 + lroundf(68 * sinf(PI + fraction * PI));
    for (int i = 0; i < 8; i++) {
      const float r = i * PI / 4 + (f.ms && (f.ms / 500) % 2 ? PI / 8 : 0);
      t.drawLine(x + lroundf(13 * cosf(r)), y + lroundf(13 * sinf(r)), x + lroundf(18 * cosf(r)), y + lroundf(18 * sinf(r)), AMBER);
    }
    t.fillCircle(x, y, 10, AMBER);
  } else {
    drawMoon(t, 120, 70, 14, moonPhase(f.now), f.s->lat < 0);
  }
  t.drawFastHLine(30, 122, 180, p.glow);
  for (int i = 0; i < 3; i++) wave(t, 128 + i * 5, 68 + i * 16, 172 - i * 16, p.sea, 1, spin(f, 2500) * (i % 2 ? -1 : 1));
  auto row = [&](const char *name, time_t when, int y, uint16_t color) {
    caption(t, name, y + 4, MUTED, 80);
    t.setFont(FONTS[0]); t.setTextSize(1); t.setTextColor(color); t.setCursor(122, y + 13);
    t.print(when ? clockTime(when, *f.s) : String("--")); t.setFont(nullptr);
  };
  row("FIRST LIGHT", f.dawn, 146, p.accent);
  row("SUNRISE", f.rise, 164, WHITE);
  row("SUNSET", f.set, 182, WHITE);
  row("LAST LIGHT", f.dusk, 200, p.accent);
}

// ---- Barometer ----
inline void viewBaro(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette(f.s->rightTheme);
  face(t, p);
  header(t, f, "BAROMETER", p);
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
  if (!isnan(change)) caption(t, change < -3 ? "weather may be turning" : "over the last 3 hours", 202, MUTED);
}

// ---- Marine conditions ----
inline void viewMarine(Adafruit_GFX &t, const Frame &f) {
  const Palette p = palette(f.s->rightTheme);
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
  const Palette p = palette(f.s->rightTheme);
  const Conditions &d = *f.d;
  face(t, p);
  header(t, f, "AIR / SEA", p);
  auto toC = [&](float v) { return f.s->units ? v : (v - 32) / 1.8f; };
  thermometer(t, 78, toC(d.airTemp), AMBER);
  thermometer(t, 162, toC(d.seaTemp), SEA_GLOW);
  auto value = [&](float v, int x, const char *name) {
    const String s = tempText(v, *f.s);
    t.setFont(FONTS[1]); t.setTextSize(1);
    int16_t bx, by; uint16_t w, h; t.getTextBounds(s, 0, 0, &bx, &by, &w, &h);
    t.setTextColor(WHITE); t.setCursor(x - w / 2, 192); t.print(s); t.setFont(nullptr);
    caption(t, name, 200, p.soft, x);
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
inline void bigDigit(Adafruit_GFX &t,int x,int y,int d,uint16_t color){
  static const uint8_t SEG[10]={0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F};
  const int w=34,h=60,k=8,half=h/2;
  const uint8_t m=SEG[d];
  auto bar=[&](int bx,int by,int bw,int bh){t.fillRoundRect(bx,by,bw,bh,3,color);};
  if(m&0x01)bar(x+3,y,w-6,k);
  if(m&0x02)bar(x+w-k,y+3,k,half-3);
  if(m&0x04)bar(x+w-k,y+half,k,half-3);
  if(m&0x08)bar(x+3,y+h-k,w-6,k);
  if(m&0x10)bar(x,y+half,k,half-3);
  if(m&0x20)bar(x,y+3,k,half-3);
  if(m&0x40)bar(x+3,y+half-k/2,w-6,k);
}
inline void drawClock(Adafruit_GFX &t, const Frame &f) {
  const Settings &s = *f.s;
  const Palette p = palette(s.clockTheme);
  face(t, p);
  if (s.clockTheme == THEME_COASTAL) {
    wave(t, 26, 82, 158, SEA_GLOW, 3, spin(f, 3000));
    if (!f.address.length()) {
      wave(t, 214, 68, 172, SEA_GLOW, 2, -spin(f, 3500));
      wave(t, 224, 88, 152, SEA_MID, 2, spin(f, 4500));
    }
  } else if (s.clockTheme == THEME_CLASSIC) {
    caption(t, "T I D E L A N T E R N", 26, CYAN);
  }
  if (f.now < 1700000000) {
    center(t, "SYNCING TIME", 106, 2, WHITE);
  } else {
    struct tm now; time_t when = f.now; localtime_r(&when, &now);
    int hour = now.tm_hour;
    if (!s.clock24) hour = hour % 12 ? hour % 12 : 12;
    char b[32];
    if (s.clockWeather && !isnan(f.d->airTemp))
      center(t, tempText(f.d->airTemp, s) + "  " + weatherWord(f.d->weatherCode), 42, 1, p.soft, 170);
    // Large rounded digits, centred whether the hour has one figure or two.
    const bool two = hour >= 10 || s.clock24 || s.leadingZero;
    int x = (240 - ((two ? 80 : 40) + 14 + 80 - 6)) / 2;
    if (two) { bigDigit(t, x, 66, hour / 10, WHITE); x += 40; }
    bigDigit(t, x, 66, hour % 10, WHITE); x += 34;
    t.fillCircle(x + 7, 84, 4, p.accent); t.fillCircle(x + 7, 106, 4, p.accent); x += 14;
    bigDigit(t, x, 66, now.tm_min / 10, WHITE); bigDigit(t, x + 40, 66, now.tm_min % 10, WHITE);
    if (s.seconds) {  // a dot travels round the edge once a minute
      for (int i = 0; i <= now.tm_sec; i++) {
        const float a = i * PI / 30 - PI / 2;
        t.fillCircle(120 + lroundf(110 * cosf(a)), 120 + lroundf(110 * sinf(a)), i == now.tm_sec ? 3 : 1, i == now.tm_sec ? WHITE : p.accent);
      }
    }
    String line = f.zone;
    if (!s.clock24) line = String(now.tm_hour < 12 ? "AM" : "PM") + (line.length() ? "  " + line : String(""));
    center(t, line, 128, 1, p.accent, 180);
    static const char *const DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *const MONTHS[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    const int y = now.tm_year + 1900, m = now.tm_mon + 1, day = now.tm_mday;
    if (s.dateStyle == 1) snprintf(b, sizeof(b), "%02d/%02d/%04d", m, day, y);
    else if (s.dateStyle == 2) snprintf(b, sizeof(b), "%02d/%02d/%04d", day, m, y);
    else if (s.dateStyle == 3) snprintf(b, sizeof(b), "%04d-%02d-%02d", y, m, day);
    else snprintf(b, sizeof(b), "%s %d", MONTHS[now.tm_mon], day);
    if (s.clockTheme != THEME_MINIMAL) {
      center(t, DAYS[now.tm_wday], 148, 2, AMBER);
      center(t, b, 176, s.dateStyle ? 1 : 2, AMBER, 170);
    } else {
      center(t, b, 160, 2, MUTED);
    }
  }
  if (f.address.length()) {
    t.fillRect(44, 197, 152, 24, p.back);
    caption(t, "SETTINGS PAGE", 199, CYAN);
    caption(t, f.address, 211, WHITE);
  }
}

inline void drawSetup(Adafruit_GFX &t, const String &password) {
  face(t, palette(THEME_CLASSIC));
  center(t, "SETUP WI-FI", 36, 1, AMBER);
  center(t, "TideLantern-Setup", 68, 1, WHITE);
  center(t, "PASSWORD", 100, 1, MUTED);
  center(t, password, 122, 3, WHITE);
  center(t, "then open", 162, 1, MUTED);
  center(t, "192.168.4.1", 184, 1, AMBER);
}
inline void drawMessage(Adafruit_GFX &t, const char *top, const char *bottom) {
  face(t, palette(THEME_CLASSIC));
  center(t, top, 92, 2, WHITE);
  center(t, bottom, 124, 2, CYAN);
}
