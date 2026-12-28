// Data shared by the network task, the screens and the settings page,
// plus the small amount of tide and sky arithmetic they need.
#pragma once
#include <Arduino.h>
#include <math.h>
#include <time.h>

enum View : uint8_t {
  VIEW_TIDES, VIEW_MARINE, VIEW_GAUGE, VIEW_TEMPS, VIEW_LOWS, VIEW_MOON, VIEW_DAYLIGHT, VIEW_BARO,
  VIEW_COUNT, VIEW_ROTATE = VIEW_COUNT
};
enum ClockFace : uint8_t { FACE_HARBOR, FACE_DIAL, FACE_SHIP, FACE_SIMPLE, FACE_COUNT };
enum Scheme : uint8_t { SCHEME_COLOUR, SCHEME_AMBER, SCHEME_RED };

struct Settings {
  String site = "Seattle, WA", ssid = "", password = "", station = "9447130";
  double lat = 47.6026, lon = -122.3393;
  int view = VIEW_ROTATE, rotation = (1 << VIEW_GAUGE) | (1 << VIEW_TIDES) | (1 << VIEW_MARINE), rotateSeconds = 20;
  int units = 0, dateStyle = 0, tzStyle = 0;
  int clockFace = FACE_HARBOR, scheme = SCHEME_COLOUR;
  bool clock24 = false, seconds = false, leadingZero = false;
  bool motion = true, clockWeather = true, modelTides = true;
  bool nightOn = false;
  int nightStart = 22 * 60, nightEnd = 7 * 60, nightLevel = 0;  // 0 dim, 1 very dim, 2 off
};

struct TideEvent { time_t t = 0; float height = 0; char kind = '?'; };
static constexpr int MAX_TIDES = 40;

struct Conditions {
  TideEvent tides[MAX_TIDES];
  int tideCount = 0;
  bool modelled = false;  // true when the tides come from the forecast model, not NOAA
  float windKn = NAN, gustKn = NAN, windDegrees = NAN, waveHeight = NAN, seaTemp = NAN, airTemp = NAN;
  float pressure = NAN, pressureChange = NAN;  // hPa now, and change over three hours
  float pressureTrail[5] = {NAN, NAN, NAN, NAN, NAN};
  int weatherCode = -1;
  uint32_t tideAt = 0, weatherAt = 0;  // millis() of the last good download
};

// ---- Tides ----
inline int nextTide(const Conditions &d, time_t now) {
  for (int i = 0; i < d.tideCount; i++)
    if (d.tides[i].t > now) return i;
  return -1;
}
// Smooth estimate between a high and a low. NAN outside the loaded events.
inline float tideHeightAt(const Conditions &d, time_t when) {
  for (int i = 0; i + 1 < d.tideCount; i++) {
    const TideEvent &a = d.tides[i], &b = d.tides[i + 1];
    if (a.t <= when && when <= b.t && b.t > a.t) {
      const float f = float(when - a.t) / float(b.t - a.t);
      return a.height + (b.height - a.height) * (1.0f - cosf(f * PI)) * 0.5f;
    }
  }
  return NAN;
}
inline void tideLimits(const Conditions &d, float &low, float &high) {
  low = 1e6f; high = -1e6f;
  for (int i = 0; i < d.tideCount; i++) {
    low = min(low, d.tides[i].height);
    high = max(high, d.tides[i].height);
  }
  if (high - low < 0.5f) high = low + 0.5f;
}
// Turns hourly sea levels into high and low events. A parabola through the
// three points around each turn gives the time to within a few minutes.
inline int tidesFromHourly(const time_t *t, const float *v, int n, TideEvent *out, int room) {
  int count = 0;
  for (int i = 1; i + 1 < n && count < room; i++) {
    if (isnan(v[i - 1]) || isnan(v[i]) || isnan(v[i + 1])) continue;
    const bool high = v[i] > v[i - 1] && v[i] >= v[i + 1];
    const bool low = v[i] < v[i - 1] && v[i] <= v[i + 1];
    if (!high && !low) continue;
    const float bend = v[i - 1] - 2 * v[i] + v[i + 1];
    const float shift = bend == 0 ? 0 : 0.5f * (v[i - 1] - v[i + 1]) / bend;
    TideEvent e;
    e.t = t[i] + (time_t)lroundf(shift * 3600);
    e.height = v[i] - 0.25f * (v[i - 1] - v[i + 1]) * shift;
    e.kind = high ? 'H' : 'L';
    // Ignore small ripples that are not real turns of the tide.
    if (count && out[count - 1].kind == e.kind) {
      if ((high && e.height > out[count - 1].height) || (!high && e.height < out[count - 1].height)) out[count - 1] = e;
      continue;
    }
    out[count++] = e;
  }
  return count;
}

// ---- Sun and moon ----
// Height of the sun above the horizon in degrees (standard low-precision formula).
inline double sunAltitude(time_t utc, double lat, double lon) {
  const double D = M_PI / 180.0, n = utc / 86400.0 - 10957.5;
  const double L = 280.460 + 0.9856474 * n, g = (357.528 + 0.9856003 * n) * D;
  const double lam = (L + 1.915 * sin(g) + 0.020 * sin(2 * g)) * D, eps = (23.439 - 0.0000004 * n) * D;
  const double dec = asin(sin(eps) * sin(lam)), ra = atan2(cos(eps) * sin(lam), cos(lam));
  const double H = fmod(18.697374558 + 24.06570982441908 * n, 24.0) * 15 * D + lon * D - ra;
  return asin(sin(lat * D) * sin(dec) + cos(lat * D) * cos(dec) * cos(H)) / D;
}
// The next time after `from` that the sun crosses `level` degrees, rising or
// setting. Returns 0 if it does not within a day.
inline time_t sunCrossing(time_t from, double lat, double lon, double level, bool rising) {
  bool before = sunAltitude(from, lat, lon) > level;
  for (int i = 1; i <= 150; i++) {
    const time_t far = from + 600L * i;
    const bool after = sunAltitude(far, lat, lon) > level;
    if (after != before && after == rising) {
      time_t near = far - 600, end = far;
      for (int k = 0; k < 8; k++) {
        const time_t mid = near + (end - near) / 2;
        if ((sunAltitude(mid, lat, lon) > level) == after) end = mid; else near = mid;
      }
      return end;
    }
    before = after;
  }
  return 0;
}
// 0 = new moon, 0.5 = full moon.
inline double moonPhase(time_t utc) {
  const double p = fmod((utc - 947182440.0) / 86400.0 / 29.530588853, 1.0);
  return p < 0 ? p + 1 : p;
}
inline const char *moonName(double p) {
  if (p < 0.033 || p > 0.967) return "NEW MOON";
  if ((p > 0.217 && p < 0.283) || (p > 0.717 && p < 0.783)) return "HALF MOON";
  if (p > 0.467 && p < 0.533) return "FULL MOON";
  return p < 0.5 ? "WAXING" : "WANING";
}
// Tides are biggest around new and full moon and smallest at the half moons.
inline bool biggerTides(double p) {
  const double d = fmod(p, 0.5);
  return d < 0.125 || d > 0.375;
}
inline int daysToPhase(double p, double target) {
  double d = fmod(target - p + 1.0, 0.5);
  return (int)lround(d * 29.530588853);
}
