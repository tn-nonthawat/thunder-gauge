#pragma once
// GPS module (NMEA at 9600 baud, e.g. NEO-6M) on the Lite board: GPS TX -> GPIO0 (C3 RX).
// Read on UART0 (Serial0: with "USB CDC On Boot" Serial is the USB port, and UART1 is the K-Line).
// UART0's default TX is GPIO21 = the K-Line TX, so its TX is moved to GPIO1 (unused, nothing is ever sent).
// The position goes only to the CYD screen over ESP-NOW (its map and track log); the gauge itself never stores or
// logs it, and the phone app gets only speed, satellites and fix (ble_link.h).
// Call gpsBegin() in setup() and gpsLoop() from loop(). Values for espnow_link.h: gpsFix, gpsSats, gpsKmh,
// gpsLatE7/gpsLonE7, gpsCourse, gpsUtc (hhmmss), gpsDate (ddmmyy).
const int GPS_RX = 0, GPS_TX_UNUSED = 1;
const uint32_t GPS_STALE_MS = 2500;     // no good RMC for this long = no fix

bool gpsFix = false;                    // RMC status A, recent
uint8_t gpsSats = 0;                    // satellites in use (GGA)
float gpsKmh = 0;                       // speed over ground
int32_t gpsLatE7 = 0, gpsLonE7 = 0;     // position, degrees x 1e7
float gpsCourse = 0;                    // degrees from north (valid when moving)
uint32_t gpsUtc = 0, gpsDate = 0;       // hhmmss and ddmmyy from RMC
uint32_t gpsAt = 0, gpsSentences = 0;   // last valid RMC, sentences with a good checksum
bool gpsSeen = false;                   // any NMEA at all since boot (wiring check)
uint32_t gpsBytes = 0;                  // raw bytes received (wiring check)
// details for the CYD's GPS tab (GGA / GSA / GSV)
uint8_t gpsFixQ = 0, gpsFixType = 1, gpsView = 0;
float gpsHdop = 99.99f, gpsPdop = 99.99f, gpsAlt = 0;
struct GpsSat { uint8_t sys, prn, elev, snr; uint16_t az; uint32_t at, usedAt; };
GpsSat gpsSatTab[24];                   // satellites heard in GSV, dropped after 5 s
static uint8_t gpsSys(char talker) { return talker == 'P' ? 1 : talker == 'L' ? 2 : talker == 'A' ? 3 : (talker == 'B' || talker == 'D') ? 4 : 0; }
static GpsSat *gpsSatSlot(uint8_t sys, uint8_t prn, bool make) {
  GpsSat *old = nullptr;
  for (auto &t : gpsSatTab) {
    if (t.prn == prn && t.at && (t.sys == sys || !sys)) return &t;
    if (!old || t.at < old->at) old = &t;
  }
  if (!make) return nullptr;
  *old = {sys, prn, 0, 0, 0, 0, 0};
  return old;
}

void gpsBegin() { Serial0.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX_UNUSED); }

static bool gpsChecksumOk(const char *s) {   // $....*hh
  if (*s != '$') return false;
  uint8_t x = 0; s++;
  while (*s && *s != '*') x ^= (uint8_t)*s++;
  if (*s != '*' || !s[1] || !s[2]) return false;
  return (uint8_t)strtoul(s + 1, nullptr, 16) == x;
}
// field n (0 = sentence id) of a comma list, copied into out
static void gpsField(const char *s, int n, char *out, int cap) {
  for (int i = 0; i < n && *s; s++) if (*s == ',') i++;
  int k = 0;
  while (*s && *s != ',' && *s != '*' && k < cap - 1) out[k++] = *s++;
  out[k] = 0;
}
static void gpsSentence(const char *s) {
  if (!gpsChecksumOk(s) || strlen(s) < 7) return;
  gpsSentences++; gpsSeen = true;
  const char *id = s + 3;               // after $GP / $GN / $GL
  char f[16];
  if (!strncmp(id, "RMC", 3)) {
    gpsField(s, 2, f, sizeof f);
    if (f[0] == 'A') {
      gpsField(s, 7, f, sizeof f);      // knots
      float kmh = atof(f) * 1.852f;
      gpsKmh = kmh < 1.5f ? 0 : kmh;    // standing still reads 0-1 km/h of noise
      char g[4];
      gpsField(s, 3, f, sizeof f); gpsField(s, 4, g, sizeof g);   // ddmm.mmmm, N/S
      double v = atof(f); double deg = floor(v / 100) + fmod(v, 100) / 60;
      gpsLatE7 = (int32_t)llround((g[0] == 'S' ? -deg : deg) * 1e7);
      gpsField(s, 5, f, sizeof f); gpsField(s, 6, g, sizeof g);   // dddmm.mmmm, E/W
      v = atof(f); deg = floor(v / 100) + fmod(v, 100) / 60;
      gpsLonE7 = (int32_t)llround((g[0] == 'W' ? -deg : deg) * 1e7);
      gpsField(s, 8, f, sizeof f); if (f[0]) gpsCourse = atof(f);
      gpsField(s, 1, f, sizeof f); gpsUtc = (uint32_t)atol(f);
      gpsField(s, 9, f, sizeof f); gpsDate = (uint32_t)atol(f);
      gpsAt = millis();
    }
  } else if (!strncmp(id, "GGA", 3)) {
    gpsField(s, 6, f, sizeof f); gpsFixQ = (uint8_t)atoi(f);
    gpsField(s, 7, f, sizeof f); gpsSats = (uint8_t)atoi(f);
    gpsField(s, 8, f, sizeof f); if (f[0]) gpsHdop = atof(f);
    gpsField(s, 9, f, sizeof f); if (f[0]) gpsAlt = atof(f);
  } else if (!strncmp(id, "GSA", 3)) {
    uint8_t sys = gpsSys(s[2]);
    gpsField(s, 2, f, sizeof f); gpsFixType = f[0] ? (uint8_t)atoi(f) : 1;
    for (int i = 3; i <= 14; i++) {
      gpsField(s, i, f, sizeof f);
      int prn = atoi(f);
      if (prn > 0) { GpsSat *t = gpsSatSlot(sys, prn, false); if (t) t->usedAt = millis(); }
    }
    gpsField(s, 15, f, sizeof f); if (f[0]) gpsPdop = atof(f);
  } else if (!strncmp(id, "GSV", 3)) {
    uint8_t sys = gpsSys(s[2]);
    gpsField(s, 3, f, sizeof f); if (f[0]) gpsView = (uint8_t)atoi(f);
    for (int g = 0; g < 4; g++) {
      gpsField(s, 4 + g * 4, f, sizeof f);
      int prn = atoi(f);
      if (prn <= 0 || prn > 255) continue;
      GpsSat *t = gpsSatSlot(sys, prn, true);
      gpsField(s, 5 + g * 4, f, sizeof f); t->elev = (uint8_t)constrain(atoi(f), 0, 90);
      gpsField(s, 6 + g * 4, f, sizeof f); t->az = (uint16_t)constrain(atoi(f), 0, 359);
      gpsField(s, 7 + g * 4, f, sizeof f); t->snr = (uint8_t)constrain(atoi(f), 0, 99);
      t->at = millis();
    }
  }
}
void gpsLoop() {
  static char line[100]; static int n = 0;
  while (Serial0.available()) {
    char c = Serial0.read();
    gpsBytes++;
    if (c == '$') n = 0;
    if (c == '\n' || c == '\r') { if (n) { line[n] = 0; gpsSentence(line); } n = 0; }
    else if (n < (int)sizeof line - 1) line[n++] = c;
  }
  gpsFix = gpsAt && millis() - gpsAt < GPS_STALE_MS;
  static bool logged = false;
  if (!logged && gpsSeen) { logged = true; logLine("GPS: ได้ข้อมูลจากโมดูลแล้ว (GPIO0, 9600)"); }
  if (!logged && millis() > 10000) {
    logged = true;
    logLine("GPS: ไม่ได้ยินโมดูล (ไบต์ที่เข้ามา " + String(gpsBytes) + ") เช็คสาย GPS TX -> GPIO0 และไฟเลี้ยง");
  }
}
