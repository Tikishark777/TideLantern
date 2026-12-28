/*
 * TideLantern v3.0.0 - tides, marine conditions and a clock on two round screens.
 * John Christensen (@Tikishark777). MIT License.
 * Pin layout follows GulfCoastMaker's SkyOrb.
 * Data: NOAA CO-OPS predictions, Open-Meteo forecasts, OpenStreetMap place search.
 * Not for navigation or safety decisions.
 */
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <SPI.h>
#include <Adafruit_GC9A01A.h>
#include <ArduinoJson.h>
#include <time.h>
#include "band_canvas.h"
#include "model.h"
#include "views.h"
#include "web_ui.h"

static const char VERSION[] = "3.0.0";
static const char AGENT[] = "TideLantern/3.0.0 (+https://github.com/Tikishark777/TideLantern)";

static Adafruit_GC9A01A rightTft(5, 2, 4);     // CS, DC, RES
static Adafruit_GC9A01A leftTft(16, 17, 21);
static WebServer server(80);
static DNSServer dns;
static Preferences prefs;
static SemaphoreHandle_t guard;
static SemaphoreHandle_t downloading;  // one secure connection at a time

static Settings settings;          // changed only by the main loop, under guard
static Conditions conditions;      // changed by the network task, under guard
static String zoneName = "";       // IANA name from the forecast
static int zoneOffset = 0;
static String apPassword, pagePassword;
static volatile bool fetchWanted = true, zoneChanged = false, redraw = true;
static bool apMode = false;
static uint32_t connectedAt = 0;

static Settings snapshot() {
  xSemaphoreTake(guard, portMAX_DELAY);
  Settings s = settings;
  xSemaphoreGive(guard);
  return s;
}

// ==== Drawing ====
static BandCanvas band;
static int brightness = 100, colourScheme = 0;
static int tiltLeft = 0, tiltRight = 0;
static constexpr int TILT_MAX = 10, TILT_STRIP = 24, TILT_WINDOW = 3 * TILT_STRIP;
static uint16_t *tiltBuffer = nullptr;  // only claimed if a screen is tilted
static bool tiltReady() {
  if (!tiltBuffer) tiltBuffer = (uint16_t *)malloc(TILT_WINDOW * BandCanvas::SIZE * 2);
  return tiltBuffer != nullptr;
}
static inline void dimPixels(uint16_t *px, int count) {
  if (brightness >= 100) return;
  for (int i = 0; i < count; i++) {
    const uint16_t c = px[i];
    px[i] = (((c >> 11) * brightness / 100) << 11) | ((((c >> 5) & 63) * brightness / 100) << 5) | ((c & 31) * brightness / 100);
  }
}
static inline uint32_t spread(uint16_t c) { return (c | ((uint32_t)c << 16)) & 0x07E0F81F; }
static inline uint32_t mix(uint32_t a, uint32_t b, uint32_t f) { return ((a * (32 - f) + b * f) >> 5) & 0x07E0F81F; }
static inline void finishPixels(uint16_t *px, int count) {
  tint(px, count, colourScheme);
  dimPixels(px, count);
}
// Strip-by-strip drawing turned about the centre of the screen. The last three
// strips are kept so that each finished row can be sampled from them.
template <typename Draw>
static void presentTilted(Adafruit_GC9A01A &tft, Draw draw, int degrees) {
  const int SIZE = BandCanvas::SIZE, ROWS = BandCanvas::ROWS;
  const float angle = degrees * PI / 180.0f, co = cosf(angle), si = sinf(angle);
  const int32_t stepX = lroundf(co * 65536), stepY = lroundf(-si * 65536);
  uint16_t *out = band.pixels();
  int row = 0;
  for (int top = 0; top < SIZE; top += TILT_STRIP) {
    band.startBand(top, tiltBuffer + (top % TILT_WINDOW) * SIZE, TILT_STRIP);
    draw(band);
    const int ready = top + TILT_STRIP - 1;
    for (; row < SIZE; row++) {
      const float dy = row - 119.5f;
      if (min((int)floorf(co * dy + fabsf(si) * 119.5f + 119.5f) + 1, SIZE - 1) > ready) break;
      int32_t x = lroundf((-co * 119.5f + si * dy + 119.5f) * 65536);
      int32_t y = lroundf((si * 119.5f + co * dy + 119.5f) * 65536);
      uint16_t *line = out + (row % ROWS) * SIZE;
      for (int col = 0; col < SIZE; col++, x += stepX, y += stepY) {
        const int ix = x >> 16, iy = y >> 16;
        auto at = [&](int px, int py) -> uint32_t {
          if (px < 0 || px >= SIZE || py < 0 || py >= SIZE) return 0;
          return spread(tiltBuffer[(py % TILT_WINDOW) * SIZE + px]);
        };
        const uint32_t fx = (x >> 11) & 31, fy = (y >> 11) & 31;
        const uint32_t v = mix(mix(at(ix, iy), at(ix + 1, iy), fx), mix(at(ix, iy + 1), at(ix + 1, iy + 1), fx), fy);
        line[col] = (uint16_t)(v | (v >> 16));
      }
      if (row % ROWS == ROWS - 1) {
        finishPixels(out, SIZE * ROWS);
        tft.drawRGBBitmap(0, row - ROWS + 1, out, SIZE, ROWS);
      }
    }
  }
}
template <typename Draw>
static void present(Adafruit_GC9A01A &tft, Draw draw) {
  const int tilt = &tft == &leftTft ? tiltLeft : tiltRight;
  if (tilt && tiltReady()) { presentTilted(tft, draw, tilt); return; }
  for (int16_t top = 0; top < BandCanvas::SIZE; top += BandCanvas::ROWS) {
    band.startBand(top);
    draw(band);
    finishPixels(band.pixels(), BandCanvas::SIZE * BandCanvas::ROWS);
    tft.drawRGBBitmap(0, top, band.pixels(), BandCanvas::SIZE, BandCanvas::ROWS);
  }
}

// ==== Time zones ====
// Full daylight-saving rules for common zones, so that tide times later in the
// week stay right across a clock change. Others use the current offset.
struct Rule { const char *zone, *posix; };
static const Rule RULES[] = {
    {"America/Los_Angeles", "PST8PDT,M3.2.0,M11.1.0"}, {"America/Vancouver", "PST8PDT,M3.2.0,M11.1.0"},
    {"America/Denver", "MST7MDT,M3.2.0,M11.1.0"}, {"America/Phoenix", "MST7"},
    {"America/Chicago", "CST6CDT,M3.2.0,M11.1.0"}, {"America/New_York", "EST5EDT,M3.2.0,M11.1.0"},
    {"America/Detroit", "EST5EDT,M3.2.0,M11.1.0"}, {"America/Toronto", "EST5EDT,M3.2.0,M11.1.0"},
    {"America/Halifax", "AST4ADT,M3.2.0,M11.1.0"}, {"America/St_Johns", "NST3:30NDT,M3.2.0,M11.1.0"},
    {"America/Anchorage", "AKST9AKDT,M3.2.0,M11.1.0"}, {"America/Juneau", "AKST9AKDT,M3.2.0,M11.1.0"},
    {"Pacific/Honolulu", "HST10"}, {"America/Puerto_Rico", "AST4"}, {"Pacific/Guam", "ChST-10"},
    {"Europe/London", "GMT0BST,M3.5.0/1,M10.5.0"}, {"Europe/Dublin", "GMT0IST,M3.5.0/1,M10.5.0"},
    {"Europe/Lisbon", "WET0WEST,M3.5.0/1,M10.5.0"}, {"Europe/Paris", "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Europe/Berlin", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"Europe/Madrid", "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Europe/Rome", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"Europe/Amsterdam", "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Europe/Stockholm", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"Europe/Oslo", "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Europe/Copenhagen", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"Europe/Athens", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
    {"Europe/Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4"}, {"Asia/Tokyo", "JST-9"},
    {"Asia/Kolkata", "IST-5:30"}, {"Australia/Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
    {"Australia/Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3"}, {"Australia/Brisbane", "AEST-10"},
    {"Australia/Perth", "AWST-8"}, {"Pacific/Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3"}};
static bool knownZone = false;
static String shownZone;  // main loop's copy of zoneName
static void applyZone() {
  xSemaphoreTake(guard, portMAX_DELAY);
  const String name = zoneName;
  const int offset = zoneOffset;
  xSemaphoreGive(guard);
  shownZone = name;
  String rule;
  for (const Rule &r : RULES)
    if (name == r.zone) rule = r.posix;
  knownZone = rule.length() > 0;
  if (!knownZone) {  // POSIX offsets count the other way round
    char b[24];
    const int a = abs(offset);
    snprintf(b, sizeof(b), "LCL%c%d:%02d", offset >= 0 ? '-' : '+', a / 3600, (a % 3600) / 60);
    rule = b;
  }
  setenv("TZ", rule.c_str(), 1);
  tzset();
}
static String zoneLabel(const Settings &s, time_t now) {
  if (s.tzStyle == 2 || !shownZone.length()) return "";
  struct tm t;
  localtime_r(&now, &t);
  if (s.tzStyle == 0 && knownZone) {
    char b[10];
    strftime(b, sizeof(b), "%Z", &t);
    return b;
  }
  char b[8];
  strftime(b, sizeof(b), "%z", &t);  // e.g. -0700
  return "UTC" + String(b).substring(0, 3) + ":" + String(b).substring(3);
}

// ==== Saved settings ====
static void savePrefs() {
  const Settings s = snapshot();
  prefs.putString("site", s.site); prefs.putString("ssid", s.ssid); prefs.putString("password", s.password);
  prefs.putString("station", s.station); prefs.putDouble("lat", s.lat); prefs.putDouble("lon", s.lon);
  for (int i = 0; i < 2; i++) {
    const String k = "go" + String(i);
    prefs.putBool((k + "on").c_str(), s.go[i].on); prefs.putString((k + "name").c_str(), s.go[i].name);
    prefs.putBool((k + "up").c_str(), s.go[i].above); prefs.putFloat((k + "ft").c_str(), s.go[i].feet);
  }
  prefs.putBool("moments", s.moments); prefs.putUChar("visit", s.visitors);
  prefs.putInt("view3", s.view); prefs.putInt("rotation", s.rotation); prefs.putInt("period", s.rotateSeconds);
  prefs.putUChar("units", s.units); prefs.putUChar("date", s.dateStyle); prefs.putUChar("tzstyle", s.tzStyle);
  prefs.putUChar("face", s.clockFace); prefs.putUChar("scheme", s.scheme);
  prefs.putBool("clock24", s.clock24); prefs.putBool("seconds", s.seconds); prefs.putBool("leadzero", s.leadingZero);
  prefs.putBool("motion", s.motion); prefs.putBool("clkwx", s.clockWeather); prefs.putBool("model", s.modelTides);
  prefs.putBool("night", s.nightOn); prefs.putInt("nstart", s.nightStart); prefs.putInt("nend", s.nightEnd);
  prefs.putInt("nlevel", s.nightLevel); prefs.putInt("tiltl", tiltLeft); prefs.putInt("tiltr", tiltRight);
}
static void loadPrefs() {
  prefs.begin("tidelantern", false);
  Settings &s = settings;
  s.site = prefs.getString("site", s.site); s.ssid = prefs.getString("ssid", ""); s.password = prefs.getString("password", "");
  s.station = prefs.getString("station", s.station); s.lat = prefs.getDouble("lat", s.lat); s.lon = prefs.getDouble("lon", s.lon);
  if (prefs.isKey("view3")) {
    s.view = constrain(prefs.getInt("view3"), 0, (int)VIEW_ROTATE);
    s.rotation = prefs.getInt("rotation", s.rotation) & ((1 << VIEW_COUNT) - 1);
  } else if (prefs.isKey("view2")) {  // version 2 numbered "my rotation" as 8
    const int old = prefs.getInt("view2");
    s.view = old == 8 ? (int)VIEW_ROTATE : constrain(old, 0, 7);
    s.rotation = prefs.getInt("rotation", s.rotation) & ((1 << VIEW_COUNT) - 1);
  } else if (prefs.isKey("view")) {  // carry over the choice made in version 1
    const int old = prefs.getUChar("view", 2);
    s.view = old == 0 ? VIEW_TIDES : old == 1 ? VIEW_MARINE : old == 3 ? VIEW_TEMPS : VIEW_ROTATE;
    if (old == 2) s.rotation = (1 << VIEW_TIDES) | (1 << VIEW_MARINE);
    if (old == 4) s.rotation = (1 << VIEW_TIDES) | (1 << VIEW_MARINE) | (1 << VIEW_TEMPS);
  }
  for (int i = 0; i < 2; i++) {
    const String k = "go" + String(i);
    s.go[i].on = prefs.getBool((k + "on").c_str(), s.go[i].on); s.go[i].name = prefs.getString((k + "name").c_str(), s.go[i].name);
    s.go[i].above = prefs.getBool((k + "up").c_str(), s.go[i].above); s.go[i].feet = prefs.getFloat((k + "ft").c_str(), s.go[i].feet);
  }
  s.moments = prefs.getBool("moments", true); s.visitors = constrain(prefs.getUChar("visit", 0), 0, (int)VISIT_LIGHTS);
  s.rotateSeconds = constrain(prefs.getInt("period", 20), 10, 60);
  s.units = constrain(prefs.getUChar("units", 0), 0, 1); s.dateStyle = constrain(prefs.getUChar("date", 0), 0, 3);
  s.tzStyle = constrain(prefs.getUChar("tzstyle", 0), 0, 2);
  // Anyone who had the old Minimal look gets the new Simple face.
  s.clockFace = constrain(prefs.getUChar("face", prefs.getUChar("clktheme", 0) == 2 ? FACE_SIMPLE : FACE_HARBOR), 0, FACE_COUNT - 1);
  s.scheme = constrain(prefs.getUChar("scheme", 0), 0, 2);
  s.clock24 = prefs.getBool("clock24", false); s.seconds = prefs.getBool("seconds", false);
  s.leadingZero = prefs.getBool("leadzero", false); s.motion = prefs.getBool("motion", true);
  s.clockWeather = prefs.getBool("clkwx", true); s.modelTides = prefs.getBool("model", true);
  s.nightOn = prefs.getBool("night", false); s.nightStart = prefs.getInt("nstart", 22 * 60);
  s.nightEnd = prefs.getInt("nend", 7 * 60); s.nightLevel = constrain(prefs.getInt("nlevel", 0), 0, 2);
  tiltLeft = constrain(prefs.getInt("tiltl", 0), -TILT_MAX, TILT_MAX);
  tiltRight = constrain(prefs.getInt("tiltr", 0), -TILT_MAX, TILT_MAX);
  zoneName = prefs.getString("zone", ""); zoneOffset = prefs.getInt("zoneoff", 0);
  apPassword = prefs.getString("appass", ""); pagePassword = prefs.getString("webpass", "");
}

// ==== Downloads (network task only) ====
struct Turn {
  Turn() { xSemaphoreTake(downloading, portMAX_DELAY); }
  ~Turn() { xSemaphoreGive(downloading); }
};
static bool getJson(const String &url, JsonDocument &doc, JsonDocument *filter = nullptr) {
  if (WiFi.status() != WL_CONNECTED) return false;
  Turn turn;
  WiFiClientSecure client;
  client.setInsecure();  // public read-only data; the server is not verified
  client.setTimeout(12);
  HTTPClient http;
  http.setTimeout(12000);
  http.useHTTP10(true);  // lets the JSON be read straight from the connection
  if (!http.begin(client, url)) return false;
  http.addHeader("User-Agent", AGENT);
  const int code = http.GET();
  bool ok = false;
  if (code == 200)
    ok = !(filter ? deserializeJson(doc, http.getStream(), DeserializationOption::Filter(*filter))
                  : deserializeJson(doc, http.getStream()));
  http.end();
  Serial.printf("[HTTP] %d %s\n", code, ok ? "ok" : url.c_str());
  return ok;
}
static time_t readUTC(const char *str) {  // "2026-12-27 14:05" in UTC
  int y, mo, d, h, mi;
  if (!str || sscanf(str, "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) != 5) return 0;
  y -= mo <= 2;
  const int era = y / 400;
  const unsigned yoe = y - era * 400, mp = mo + (mo > 2 ? -3 : 9);
  const unsigned doy = (153 * mp + 2) / 5 + d - 1;
  const int64_t days = (int64_t)era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  return (time_t)(days * 86400 + h * 3600 + mi * 60);
}
static String dateStamp(time_t when) {
  struct tm t;
  gmtime_r(&when, &t);
  char b[12];
  strftime(b, sizeof(b), "%Y%m%d", &t);
  return b;
}
static int noaaTides(const Settings &s, TideEvent *out) {
  if (!s.station.length()) return 0;
  const time_t now = time(nullptr);
  String url = "https://api.tidesandcurrents.noaa.gov/api/prod/datagetter?product=predictions&application=TideLantern"
               "&format=json&datum=MLLW&time_zone=gmt&interval=hilo&station=" + s.station +
               "&begin_date=" + dateStamp(now - 86400) + "&end_date=" + dateStamp(now + 8 * 86400) +
               (s.units ? "&units=metric" : "&units=english");
  JsonDocument doc;
  if (!getJson(url, doc)) return 0;
  int n = 0;
  for (JsonObject x : doc["predictions"].as<JsonArray>()) {
    if (n >= MAX_TIDES) break;
    const time_t t = readUTC(x["t"] | "");
    if (!t) continue;
    out[n].t = t;
    out[n].height = atof(x["v"] | "0");
    out[n].kind = (x["type"] | "?")[0];
    n++;
  }
  return n >= 2 ? n : 0;
}
static int modelTideEvents(const Settings &s, TideEvent *out) {
  String url = "https://marine-api.open-meteo.com/v1/marine?latitude=" + String(s.lat, 5) + "&longitude=" + String(s.lon, 5) +
               "&hourly=sea_level_height_msl&past_days=1&forecast_days=8&timeformat=unixtime&cell_selection=sea";
  JsonDocument doc;
  if (!getJson(url, doc)) return 0;
  JsonArray t = doc["hourly"]["time"], v = doc["hourly"]["sea_level_height_msl"];
  static time_t when[240];
  static float level[240];
  int n = 0;
  for (; n < 240 && n < (int)t.size() && n < (int)v.size(); n++) {
    when[n] = (time_t)t[n].as<long>();
    level[n] = v[n].isNull() ? NAN : v[n].as<float>() * (s.units ? 1.0f : 3.28084f);
  }
  const int count = tidesFromHourly(when, level, n, out, MAX_TIDES);
  return count >= 4 ? count : 0;
}
static bool samePlace(const Settings &a) {  // call with guard held
  return a.lat == settings.lat && a.lon == settings.lon && a.station == settings.station &&
         a.units == settings.units && a.modelTides == settings.modelTides;
}
static bool fetchTides() {
  const Settings s = snapshot();
  static TideEvent fresh[MAX_TIDES];
  bool modelled = false;
  int n = noaaTides(s, fresh);
  // A chosen NOAA station that fails is retried, never silently replaced.
  if (!n && !s.station.length() && s.modelTides) { n = modelTideEvents(s, fresh); modelled = true; }
  if (!n) return false;
  xSemaphoreTake(guard, portMAX_DELAY);
  if (samePlace(s)) {
    memcpy(conditions.tides, fresh, n * sizeof(TideEvent));
    conditions.tideCount = n;
    conditions.modelled = modelled;
    conditions.tideAt = millis();
  }
  xSemaphoreGive(guard);
  redraw = true;
  return true;
}
// What the station's sensor reads now, next to what was forecast for that minute.
static void fetchLevel() {
  const Settings s = snapshot();
  float actual = NAN, predicted = NAN;
  time_t at = 0;
  if (s.station.length()) {
    const String base = "https://api.tidesandcurrents.noaa.gov/api/prod/datagetter?application=TideLantern&format=json&datum=MLLW"
                        "&time_zone=gmt&station=" + s.station + (s.units ? "&units=metric" : "&units=english");
    JsonDocument doc;
    if (getJson(base + "&product=water_level&date=latest", doc) && !doc["data"][0]["v"].isNull()) {
      const char *stamp = doc["data"][0]["t"] | "";
      const char *value = doc["data"][0]["v"] | "";
      at = readUTC(stamp);
      if (at && *value) actual = atof(value);
      if (!isnan(actual)) {
        String when = dateStamp(at) + "%20" + String(stamp).substring(11, 16);
        doc.clear();
        if (getJson(base + "&product=predictions&interval=6&begin_date=" + when + "&end_date=" + when, doc) &&
            !doc["predictions"][0]["v"].isNull())
          predicted = atof(doc["predictions"][0]["v"] | "0");
      }
    }
  }
  xSemaphoreTake(guard, portMAX_DELAY);
  if (samePlace(s)) {
    conditions.actual = actual;
    conditions.predicted = predicted;
    conditions.actualAt = at;
  }
  xSemaphoreGive(guard);
}
static float number(JsonVariant v) { return v.isNull() ? NAN : v.as<float>(); }
static bool fetchWeather() {
  const Settings s = snapshot();
  const String where = "latitude=" + String(s.lat, 5) + "&longitude=" + String(s.lon, 5);
  bool wind = false, sea = false;
  String zone;
  int offset = 0;
  JsonDocument doc;
  if (getJson("https://api.open-meteo.com/v1/forecast?" + where +
              "&current=temperature_2m,weather_code,wind_speed_10m,wind_direction_10m,wind_gusts_10m,pressure_msl"
              "&hourly=pressure_msl&past_hours=4&forecast_hours=1&wind_speed_unit=kn&timezone=auto&temperature_unit=" +
              (s.units ? "celsius" : "fahrenheit"), doc)) {
    JsonObject c = doc["current"];
    JsonArray trail = doc["hourly"]["pressure_msl"];
    zone = doc["timezone"] | "";
    offset = doc["utc_offset_seconds"] | 0;
    xSemaphoreTake(guard, portMAX_DELAY);
    if (samePlace(s) && !c.isNull()) {
      conditions.airTemp = number(c["temperature_2m"]);
      conditions.weatherCode = c["weather_code"] | -1;
      conditions.windKn = number(c["wind_speed_10m"]);
      conditions.windDegrees = number(c["wind_direction_10m"]);
      conditions.gustKn = number(c["wind_gusts_10m"]);
      conditions.pressure = number(c["pressure_msl"]);
      const int n = trail.size();
      // The last entry is this hour; three before it is three hours ago.
      conditions.pressureChange = n >= 4 ? number(trail[n - 1]) - number(trail[n - 4]) : NAN;
      conditions.weatherAt = millis();
      wind = true;
    }
    xSemaphoreGive(guard);
  }
  doc.clear();
  if (getJson("https://marine-api.open-meteo.com/v1/marine?" + where +
              "&current=wave_height,sea_surface_temperature&cell_selection=sea&timezone=auto&length_unit=" +
              (s.units ? "metric" : "imperial") + "&temperature_unit=" + (s.units ? "celsius" : "fahrenheit"), doc)) {
    if (!zone.length()) { zone = doc["timezone"] | ""; offset = doc["utc_offset_seconds"] | 0; }
    xSemaphoreTake(guard, portMAX_DELAY);
    if (samePlace(s)) {
      conditions.waveHeight = number(doc["current"]["wave_height"]);
      conditions.seaTemp = number(doc["current"]["sea_surface_temperature"]);
      sea = true;
    }
    xSemaphoreGive(guard);
  }
  if (zone.length()) {
    xSemaphoreTake(guard, portMAX_DELAY);
    if (samePlace(s) && (zone != zoneName || offset != zoneOffset)) {
      zoneName = zone;
      zoneOffset = offset;
      zoneChanged = true;
    }
    xSemaphoreGive(guard);
  }
  redraw = true;
  return wind || sea;
}
// Runs beside the main loop, so the screens and settings page never wait.
static void networkTask(void *) {
  uint32_t tideNext = 0, weatherNext = 0, levelNext = 0;
  for (;;) {
    if (fetchWanted) { fetchWanted = false; tideNext = weatherNext = levelNext = millis(); }
    if (WiFi.status() == WL_CONNECTED && time(nullptr) > 1700000000) {
      if ((int32_t)(millis() - weatherNext) >= 0)
        weatherNext = millis() + (fetchWeather() ? 20UL : 3UL) * 60000UL;
      if ((int32_t)(millis() - tideNext) >= 0)
        tideNext = millis() + (fetchTides() ? 6UL * 60UL : 5UL) * 60000UL;
      if ((int32_t)(millis() - levelNext) >= 0) {
        fetchLevel();
        levelNext = millis() + 10UL * 60000UL;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

// ==== Wi-Fi ====
static void startAP() {
  if (apMode) return;
  WiFi.mode(WIFI_AP_STA);
  if (apPassword.length() < 8) {  // made once, unique to this clock
    static const char LETTERS[] = "abcdefghjkmnpqrstuvwxyz23456789";
    apPassword = "";
    for (int i = 0; i < 8; i++) apPassword += LETTERS[esp_random() % (sizeof(LETTERS) - 1)];
    prefs.putString("appass", apPassword);
  }
  if (WiFi.softAP("TideLantern-Setup", apPassword.c_str())) {
    apMode = true;
    dns.start(53, "*", WiFi.softAPIP());
    Serial.printf("[Setup] TideLantern-Setup / %s / http://192.168.4.1/\n", apPassword.c_str());
  }
}
static void stopAP() {
  if (!apMode) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apMode = false;
}
static void connectHome() {
  const Settings s = snapshot();
  if (!s.ssid.length()) return;
  WiFi.begin(s.ssid.c_str(), s.password.c_str());
}
static void keepNetwork() {
  static uint32_t lastCheck = 0, lostSince = 0, retried = 0;
  static bool online = false;
  const uint32_t now = millis();
  if (now - lastCheck < 1000) return;
  lastCheck = now;
  if (WiFi.status() == WL_CONNECTED) {
    lostSince = 0;
    if (!online) {
      online = true;
      connectedAt = now;
      fetchWanted = redraw = true;
      MDNS.end();
      if (MDNS.begin("tidelantern")) MDNS.addService("http", "tcp", 80);
      Serial.printf("[WiFi] http://%s/\n", WiFi.localIP().toString().c_str());
    }
    if (apMode && now - connectedAt > 10UL * 60000UL) stopAP();
  } else {
    online = false;
    if (!lostSince) lostSince = now;
    // A router may take minutes to come back after a power cut: keep trying.
    if (now - retried > 30000UL) { retried = now; connectHome(); }
    if (!apMode && (!settings.ssid.length() || now - lostSince > 60000UL)) startAP();
  }
}

// ==== Settings page ====
static void reply(JsonDocument &d, int code = 200) {
  String out;
  serializeJson(d, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", out);
}
static void fail(const String &message, int code = 400) { JsonDocument d; d["error"] = message; reply(d, code); }
static void done(const String &message) { JsonDocument d; d["message"] = message; reply(d); }
static bool signedIn() {
  if (!pagePassword.length() || server.authenticate("tide", pagePassword.c_str())) return true;
  server.requestAuthentication(BASIC_AUTH, "TideLantern", "Password needed");
  return false;
}
// Changes must come from our own page. Other websites cannot add this header.
static bool ownPage() {
  if (!signedIn()) return false;
  if (server.header("X-Tide") == "1") return true;
  fail("Reload the settings page and try again", 403);
  return false;
}
static String hhmm(int m) { char b[16]; snprintf(b, sizeof(b), "%02d:%02d", m / 60, m % 60); return b; }
static void sendState() {
  const Settings s = snapshot();
  xSemaphoreTake(guard, portMAX_DELAY);
  static Conditions c;
  c = conditions;
  xSemaphoreGive(guard);
  JsonDocument d;
  const bool online = WiFi.status() == WL_CONNECTED;
  d["version"] = VERSION; d["connected"] = online; d["ip"] = online ? WiFi.localIP().toString() : String("192.168.4.1");
  d["network"] = online ? WiFi.SSID() : String(""); d["locked"] = pagePassword.length() > 0;
  d["siteName"] = s.site; d["lat"] = s.lat; d["lon"] = s.lon; d["station"] = s.station; d["modelTides"] = s.modelTides;
  d["view"] = s.view; d["rotation"] = s.rotation; d["rotateSeconds"] = s.rotateSeconds;
  d["units"] = s.units; d["dateStyle"] = s.dateStyle; d["tzStyle"] = s.tzStyle;
  d["clockFace"] = s.clockFace; d["scheme"] = s.scheme; d["clock24"] = s.clock24;
  d["seconds"] = s.seconds; d["leadingZero"] = s.leadingZero; d["motion"] = s.motion; d["clockWeather"] = s.clockWeather;
  JsonArray go = d["go"].to<JsonArray>();
  for (int i = 0; i < 2; i++) {
    JsonObject g = go.add<JsonObject>();
    g["on"] = s.go[i].on; g["name"] = s.go[i].name; g["above"] = s.go[i].above;
    g["level"] = serialized(String(ruleLevel(s.go[i], s.units), 1));
  }
  d["moments"] = s.moments; d["visitors"] = s.visitors;
  d["nightOn"] = s.nightOn; d["nightStart"] = hhmm(s.nightStart); d["nightEnd"] = hhmm(s.nightEnd);
  d["nightLevel"] = s.nightLevel; d["tiltLeft"] = tiltLeft; d["tiltRight"] = tiltRight;
  const time_t now = time(nullptr);
  const int next = nextTide(c, now);
  d["modelled"] = c.modelled;
  if (next >= 0) {
    d["nextKind"] = c.tides[next].kind == 'H' ? "High" : "Low";
    d["nextTime"] = clockTime(c.tides[next].t, s);
    d["nextHeight"] = heightText(c.tides[next].height, s);
  }
  if (!isnan(c.windKn)) d["wind"] = String((int)lroundf(c.windKn)) + " kn";
  if (!isnan(c.waveHeight)) d["waves"] = heightText(c.waveHeight, s);
  if (!isnan(c.seaTemp)) d["sea"] = tempText(c.seaTemp, s);
  if (!isnan(c.airTemp)) d["air"] = tempText(c.airTemp, s);
  JsonArray events = d["events"].to<JsonArray>();
  for (int i = 0; i < c.tideCount; i++) {
    if (c.tides[i].t < now - 6 * 3600 || c.tides[i].t > now + 48 * 3600) continue;
    JsonObject e = events.add<JsonObject>();
    e["epoch"] = (long)c.tides[i].t; e["height"] = c.tides[i].height; e["type"] = String(c.tides[i].kind);
  }
  reply(d);
}
static bool flag(const char *name, bool old) { return server.hasArg(name) ? server.arg(name) == "1" : old; }
static int pick(const char *name, int old, int low, int high) {
  return server.hasArg(name) ? constrain((int)server.arg(name).toInt(), low, high) : old;
}
static int minutesArg(const char *name, int old) {
  int h, m;
  return server.hasArg(name) && sscanf(server.arg(name).c_str(), "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60
             ? h * 60 + m : old;
}
static void saveSettings() {
  Settings s = snapshot();
  const Settings before = s;
  if (server.hasArg("lat") || server.hasArg("lon")) {
    const double lat = server.arg("lat").toDouble(), lon = server.arg("lon").toDouble();
    if (!server.arg("lat").length() || !server.arg("lon").length() || !isfinite(lat) || !isfinite(lon) ||
        fabs(lat) > 90 || fabs(lon) > 180) { fail("Check the latitude and longitude"); return; }
    s.lat = lat; s.lon = lon;
  }
  if (server.hasArg("siteName")) {
    String name = server.arg("siteName");
    name.trim();
    if (!name.length()) { fail("Give the location a name"); return; }
    s.site = name.substring(0, 64);
  }
  if (server.hasArg("station")) {
    String id = server.arg("station");
    id.trim();
    bool ok = id.length() <= 10;
    for (unsigned i = 0; i < id.length(); i++) ok = ok && isalnum((uint8_t)id[i]);
    if (!ok) { fail("That is not a NOAA station ID"); return; }
    s.station = id;
  }
  s.modelTides = flag("modelTides", s.modelTides);
  s.view = pick("view", s.view, 0, VIEW_ROTATE);
  s.rotation = pick("rotation", s.rotation, 0, (1 << VIEW_COUNT) - 1);
  if (s.view == VIEW_ROTATE && !s.rotation) { fail("Tick at least one view to rotate"); return; }
  s.rotateSeconds = pick("rotateSeconds", s.rotateSeconds, 10, 60);
  s.units = pick("units", s.units, 0, 1); s.dateStyle = pick("dateStyle", s.dateStyle, 0, 3);
  s.tzStyle = pick("tzStyle", s.tzStyle, 0, 2); s.clockFace = pick("clockFace", s.clockFace, 0, FACE_COUNT - 1);
  s.scheme = pick("scheme", s.scheme, 0, 2);
  s.clock24 = flag("clock24", s.clock24); s.seconds = flag("seconds", s.seconds);
  s.leadingZero = flag("leadingZero", s.leadingZero); s.motion = flag("motion", s.motion);
  for (int i = 0; i < 2; i++) {
    const String k = String(i);
    s.go[i].on = flag(("goOn" + k).c_str(), s.go[i].on);
    s.go[i].above = flag(("goAbove" + k).c_str(), s.go[i].above);
    if (server.hasArg("goName" + k)) {
      String name = server.arg("goName" + k);
      name.trim();
      s.go[i].name = name.length() ? name.substring(0, 16) : String("My tide");
    }
    if (server.arg("goLevel" + k).length()) {  // sent in the units now chosen
      const float level = server.arg("goLevel" + k).toFloat();
      s.go[i].feet = constrain(s.units ? level / 0.3048f : level, -10.0f, 60.0f);
    }
  }
  s.moments = flag("moments", s.moments); s.visitors = pick("visitors", s.visitors, 0, VISIT_LIGHTS);
  s.clockWeather = flag("clockWeather", s.clockWeather); s.nightOn = flag("nightOn", s.nightOn);
  s.nightStart = minutesArg("nightStart", s.nightStart); s.nightEnd = minutesArg("nightEnd", s.nightEnd);
  s.nightLevel = pick("nightLevel", s.nightLevel, 0, 2);
  tiltLeft = pick("tiltLeft", tiltLeft, -TILT_MAX, TILT_MAX);
  tiltRight = pick("tiltRight", tiltRight, -TILT_MAX, TILT_MAX);
  const bool moved = s.lat != before.lat || s.lon != before.lon;
  const bool newData = moved || s.station != before.station || s.units != before.units || s.modelTides != before.modelTides;
  xSemaphoreTake(guard, portMAX_DELAY);
  settings = s;
  if (newData) conditions = Conditions();
  if (moved) { zoneName = ""; zoneOffset = 0; zoneChanged = true; }
  xSemaphoreGive(guard);
  savePrefs();
  if (newData) fetchWanted = true;
  redraw = true;
  done("Saved. No restart needed.");
}
static void searchPlaces() {
  static uint32_t last = 0;
  String q = server.arg("q");
  q.trim();
  if (q.length() < 3 || q.length() > 100) { fail("Type at least three letters"); return; }
  if (WiFi.status() != WL_CONNECTED) { fail("Connect to Wi-Fi first", 503); return; }
  if (last && millis() - last < 1500) { fail("One moment, then search again", 429); return; }
  last = millis();
  static const char HEX_DIGITS[] = "0123456789ABCDEF";
  String encoded;
  for (unsigned i = 0; i < q.length(); i++) {
    const uint8_t c = q[i];
    if (isalnum(c)) encoded += (char)c;
    else { encoded += '%'; encoded += HEX_DIGITS[c >> 4]; encoded += HEX_DIGITS[c & 15]; }
  }
  JsonDocument filter, doc;
  filter[0]["display_name"] = true; filter[0]["lat"] = true; filter[0]["lon"] = true;
  if (!getJson("https://nominatim.openstreetmap.org/search?format=jsonv2&limit=5&q=" + encoded, doc, &filter)) {
    fail("Place search is not available just now", 502);
    return;
  }
  reply(doc);
}
static void scanNetworks() {
  if (WiFi.status() != WL_CONNECTED) WiFi.disconnect(false, false);
  const int n = WiFi.scanNetworks(false, false);
  if (n < 0) { fail("Scan failed. Try again or type the name.", 503); return; }
  JsonDocument d;
  JsonArray list = d["networks"].to<JsonArray>();
  for (int i = 0; i < n && list.size() < 30; i++) {
    const String name = WiFi.SSID(i);
    bool seen = !name.length();
    for (JsonObject o : list) seen = seen || o["ssid"].as<String>() == name;
    if (seen) continue;
    JsonObject o = list.add<JsonObject>();
    o["ssid"] = name; o["rssi"] = WiFi.RSSI(i);
  }
  WiFi.scanDelete();
  reply(d);
}
static void saveWifi() {
  String ssid = server.arg("ssid"), pw = server.arg("password");
  if (!ssid.length() || ssid.length() > 32 || pw.length() > 63 || (pw.length() && pw.length() < 8)) {
    fail("Enter the network name and its password (8 characters or more)");
    return;
  }
  xSemaphoreTake(guard, portMAX_DELAY);
  settings.ssid = ssid;
  settings.password = pw;
  xSemaphoreGive(guard);
  savePrefs();
  done("Saved. Connecting now. The address for this page will appear on the clock.");
  delay(300);
  WiFi.disconnect(false, false);
  connectHome();
}
static void savePassword() {
  const String next = server.arg("password");
  if (next.length() && (next.length() < 6 || next.length() > 32)) { fail("Use 6 to 32 characters"); return; }
  for (unsigned i = 0; i < next.length(); i++)
    if (next[i] < 33 || next[i] > 126) { fail("Use letters, numbers and symbols, without spaces"); return; }
  pagePassword = next;
  prefs.putString("webpass", pagePassword);
  done(next.length() ? "Password saved. Sign in with the name tide." : "Password removed.");
}
static void initWeb() {
  server.on("/", HTTP_GET, []() { if (signedIn()) server.send_P(200, "text/html; charset=utf-8", WEB_UI); });
  server.on("/setup", HTTP_GET, []() { if (signedIn()) server.send_P(200, "text/html; charset=utf-8", WEB_UI); });
  server.on("/api/state", HTTP_GET, []() { if (signedIn()) sendState(); });
  server.on("/api/search", HTTP_GET, []() { if (signedIn()) searchPlaces(); });
  server.on("/api/wifi/scan", HTTP_GET, []() { if (signedIn()) scanNetworks(); });
  server.on("/api/settings", HTTP_POST, []() { if (ownPage()) saveSettings(); });
  server.on("/api/wifi", HTTP_POST, []() { if (ownPage()) saveWifi(); });
  server.on("/api/password", HTTP_POST, []() { if (ownPage()) savePassword(); });
  server.onNotFound([]() {
    if (apMode && server.client().localIP() == WiFi.softAPIP()) {
      server.sendHeader("Location", "http://192.168.4.1/", true);
      server.send(302, "text/plain", "");
    } else server.send(404, "text/plain", "Not found");
  });
  static const char *headers[] = {"X-Tide"};
  server.collectHeaders(headers, 1);
  server.begin();
}

// ==== Screens ====
static int brightnessFor(time_t now, const Settings &s) {
  if (!s.nightOn || now < 1700000000 || s.nightStart == s.nightEnd) return 100;
  struct tm t;
  localtime_r(&now, &t);
  const int m = t.tm_hour * 60 + t.tm_min;
  const bool night = s.nightStart < s.nightEnd ? m >= s.nightStart && m < s.nightEnd : m >= s.nightStart || m < s.nightEnd;
  return !night ? 100 : s.nightLevel == 2 ? 0 : s.nightLevel == 1 ? 25 : 50;
}
static int activeView(const Settings &s) {
  if (s.view != VIEW_ROTATE) return s.view;
  int list[VIEW_COUNT], n = 0;
  for (int i = 0; i < VIEW_COUNT; i++)
    if (s.rotation & (1 << i)) list[n++] = i;
  return n ? list[(millis() / (s.rotateSeconds * 1000UL)) % n] : VIEW_GAUGE;
}
static void updateScreens() {
  static uint32_t lastLeft = 0, lastRight = 0, lastSecond = 0, lastOnline = 0, lightAt = 0;
  static int lastView = -1;
  static bool setupShown = false;
  static Conditions c;
  static time_t dawn, rise, sunset, dusk;
  const Settings s = snapshot();
  const uint32_t ms = millis();
  const time_t now = time(nullptr);
  if (zoneChanged) {
    zoneChanged = false;
    applyZone();
    xSemaphoreTake(guard, portMAX_DELAY);
    const int offset = zoneOffset;
    xSemaphoreGive(guard);
    prefs.putString("zone", shownZone);
    prefs.putInt("zoneoff", offset);
    redraw = true;
    lightAt = 0;
  }
  const bool force = redraw;
  redraw = false;
  const int level = brightnessFor(now, s);
  const bool relight = level != brightness;
  brightness = level;
  colourScheme = s.scheme;
  if (WiFi.status() == WL_CONNECTED) lastOnline = ms;
  const bool needSetup = apMode && WiFi.status() != WL_CONNECTED && (!s.ssid.length() || ms - lastOnline > 120000UL);

  // A turn of the tide or a big tide borrows the right screen for a while.
  static Moment moment = MOMENT_NONE;
  static uint32_t momentChecked = 0;
  if (force || ms - momentChecked >= 5000UL) {
    momentChecked = ms;
    xSemaphoreTake(guard, portMAX_DELAY);
    moment = s.moments && now > 1700000000 ? momentOf(conditions, now) : MOMENT_NONE;
    xSemaphoreGive(guard);
  }
  const int view = moment ? (int)VIEW_MOMENT : activeView(s);
  // Moving pictures refresh quickly; still ones only when something changes.
  const uint32_t every = s.motion ? 180UL : 20000UL;
  const bool drawRightNow = force || relight || view != lastView || needSetup != setupShown || (!needSetup && ms - lastRight >= every);
  const bool moving = s.motion && s.clockFace == FACE_HARBOR;
  const bool drawLeftNow = force || relight || ((uint32_t)now != lastSecond && (s.seconds || now % 60 == 0 || ms - lastLeft >= 5000)) ||
                           (moving && ms - lastLeft >= 300);
  if (!drawRightNow && !drawLeftNow) return;

  xSemaphoreTake(guard, portMAX_DELAY);
  c = conditions;
  xSemaphoreGive(guard);
  // Today's sunrise and sunset only need working out now and then.
  if (now > 1700000000 && (!lightAt || ms - lightAt > 300000UL || (sunset && now > sunset) || (dusk && now > dusk))) {
    lightAt = ms ? ms : 1;
    const bool up = sunAltitude(now, s.lat, s.lon) > -0.833;
    // While the sun is up show this morning's rise; otherwise the next one.
    const time_t from = up ? now - 18 * 3600 : now;
    rise = sunCrossing(from, s.lat, s.lon, -0.833, true);
    sunset = sunCrossing(now, s.lat, s.lon, -0.833, false);
    dawn = rise ? sunCrossing(rise - 3 * 3600, s.lat, s.lon, -6, true) : 0;
    dusk = sunset ? sunCrossing(sunset - 600, s.lat, s.lon, -6, false) : 0;
  }
  // Searching a week of tides takes a moment, so it is done once a minute.
  static GoWindow windows[2];
  static uint32_t searched = 0;
  if (view == VIEW_GO && now > 1700000000 && (force || view != lastView || !searched || ms - searched > 60000UL)) {
    searched = ms ? ms : 1;
    for (int i = 0; i < 2; i++) windows[i] = s.go[i].on ? findWindow(c, s.go[i], s.units, now, s.lat, s.lon) : GoWindow();
  }
  Frame f;
  f.s = &s; f.d = &c; f.now = now; f.ms = s.motion ? (ms ? ms : 1) : 0;
  f.go[0] = windows[0]; f.go[1] = windows[1]; f.moment = moment;
  f.dawn = dawn; f.rise = rise; f.set = sunset; f.dusk = dusk;
  if (drawLeftNow) {
    lastLeft = ms; lastSecond = now;
    f.zone = zoneLabel(s, now);
    if (WiFi.status() == WL_CONNECTED && ms - connectedAt < 30000UL) f.address = WiFi.localIP().toString();
    present(leftTft, [&](Adafruit_GFX &t) { drawClock(t, f); });
  }
  if (drawRightNow) {
    lastRight = ms; lastView = view; setupShown = needSetup;
    if (needSetup) present(rightTft, [&](Adafruit_GFX &t) { drawSetup(t, apPassword); });
    else if (now < 1700000000) present(rightTft, [](Adafruit_GFX &t) { drawMessage(t, "SYNCING", "TIME"); });
    else present(rightTft, [&](Adafruit_GFX &t) { drawRight(t, view, f); });
  }
}
// Holding the BOOT button for five seconds removes a forgotten page password.
static void checkResetButton() {
  static uint32_t since = 0;
  static bool finished = false;
  if (digitalRead(0) == HIGH) { since = 0; finished = false; return; }
  if (!since) { since = millis(); return; }
  if (finished || millis() - since < 5000UL) return;
  finished = true;
  pagePassword = "";
  prefs.remove("webpass");
  present(rightTft, [](Adafruit_GFX &t) { drawMessage(t, "PASSWORD", "REMOVED"); });
  delay(3000);
  redraw = true;
}

void setup() {
  Serial.begin(115200);
  delay(250);
  guard = xSemaphoreCreateMutex();
  downloading = xSemaphoreCreateMutex();
  loadPrefs();
  pinMode(0, INPUT_PULLUP);
  SPI.begin(18, -1, 23, -1);
  pinMode(5, OUTPUT); pinMode(16, OUTPUT);
  digitalWrite(5, HIGH); digitalWrite(16, HIGH);
  rightTft.begin(27000000);
  leftTft.begin(27000000);
  present(rightTft, [](Adafruit_GFX &t) { drawMessage(t, "TIDE", "LANTERN"); });
  present(leftTft, [](Adafruit_GFX &t) { drawMessage(t, "TIDE", "LANTERN"); });
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  // Time sync is started no matter what, so it recovers whenever Wi-Fi does.
  configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
  applyZone();
  connectHome();
  if (!settings.ssid.length()) startAP();
  initWeb();
  xTaskCreatePinnedToCore(networkTask, "network", 12288, nullptr, 1, nullptr, 0);
}
void loop() {
  server.handleClient();
  if (apMode) dns.processNextRequest();
  checkResetButton();
  keepNetwork();
  updateScreens();
  delay(5);
}
