#pragma once
// ESP-NOW packets between the Thunder Gauge board and a CYD dash screen.
// Two identical copies, keep them the same:
//   Thunder Gauge:     firmware/thunder_gauge_lite/tg_link_packet.h   (gauge, sends)
//   ThunderGauge Dash: firmware/cyd_gauge_lcd/tg_link_packet.h        (screen, receives)
#include <stdint.h>

#define TGL_MAGIC   0x4754       // "TG"
#define TGL_VER     3            // 2: GPS speed added to TglLive, 3: GPS position and time
#define TGL_CHANNEL 1            // Wi-Fi channel of the gauge AP; ESP-NOW only reaches boards on the same channel

enum : uint8_t { TGL_LIVE = 1, TGL_DTC = 2, TGL_DTC_REQ = 3, TGL_GPS = 4, TGL_POW = 5, TGL_POW_SET = 6,
                 TGL_DTC_CLR = 7, TGL_DTC_CLR_RES = 8 };

// name = FNV-1a hash of the gauge's Wi-Fi name, so a screen only listens to its own gauge
struct __attribute__((packed)) TglHead { uint16_t magic; uint8_t ver, type; uint32_t name; };

// the same raw bytes as /api/live: d = engine table (lt), o = O2 table (ot), s = status table 0xD1
struct __attribute__((packed)) TglLive {
  TglHead h;
  uint8_t awake, lt, ot, dn, on, sn;
  uint16_t age;                  // ms since the engine table was read (65535 = never)
  uint8_t d[48], o[8], s[8];
  uint8_t gps;                   // bit 0 = GPS module heard since boot, bit 1 = position fix now
  uint8_t sats;                  // satellites in use
  uint16_t kmh10;                // GPS speed x10 (valid with the fix bit)
  int32_t latE7, lonE7;          // GPS position, degrees x 1e7 (valid with the fix bit)
  uint16_t course10;             // GPS course x10, degrees from north
  uint32_t utc, date;            // GPS time hhmmss and date ddmmyy (UTC)
};

// fault codes, as /api/dtc: cur = current (0x74), mem = stored (0x73), main-sub pairs; counts may exceed the arrays
struct __attribute__((packed)) TglDtc {
  TglHead h;
  uint8_t ok, nCur, nMem;
  uint8_t cur[10][2], mem[10][2];
};

// GPS details for the screen's GPS tab, once a second
#define TGL_SATS 20
struct __attribute__((packed)) TglSat {
  uint8_t sys;                   // 1 GPS, 2 GLONASS, 3 Galileo, 4 BeiDou, 0 other
  uint8_t prn, elev;             // elevation degrees (0-90)
  uint8_t az2;                   // azimuth / 2 (0-179)
  uint8_t snr;                   // dB-Hz, 0 = not tracked
  uint8_t used;                  // 1 = used in the fix
};
struct __attribute__((packed)) TglGps {
  TglHead h;
  uint8_t fixQ;                  // GGA quality: 0 none, 1 GPS, 2 DGPS
  uint8_t fixType;               // GSA: 1 none, 2 2D, 3 3D
  uint8_t used, view;            // satellites used / in view
  uint16_t hdop100, pdop100;     // x100, 9999 = unknown
  int32_t altCm;                 // altitude above sea level, cm
  uint8_t n;                     // entries in sat[]
  TglSat sat[TGL_SATS];
};

// gauge power settings, changed from the screen (SETTINGS > GAUGE). The gauge sends TGL_POW every 2 s and right
// after a change; the screen sends the same struct as TGL_POW_SET (only eco / btAuto / apMin are used from it).
// New types only: a gauge or screen without them ignores them, so TGL_VER stays 3.
struct __attribute__((packed)) TglPow {
  TglHead h;
  uint8_t eco;                   // 1 = power save: CPU 80 MHz, loop naps 5 ms, the radio naps between packets
  uint8_t btAuto;                // 1 = Bluetooth stops advertising 5 min after boot when no phone has used it
  uint8_t apMin;                 // gauge Wi-Fi off after this many minutes with no phone on it; 0 = as before
                                 // (stays on until a phone has used Bluetooth, then 10 min)
  uint8_t cpuMhz;                // now (TGL_POW only)
  uint8_t btOn, apOn;            // Bluetooth advertising or connected, gauge Wi-Fi on (TGL_POW only)
  int8_t tempC;                  // chip temperature, -128 = unknown (TGL_POW only)
};

// clear fault codes from the screen (added 2026-12-18, owner's decision). The screen sends a bare TglHead with
// TGL_DTC_CLR after the rider confirms; the gauge clears only with the engine stopped (rpm 0 in a fresh reading),
// the same checks as POST /api/dtc/clear, answers TglClr, then sends the fault codes again (TglDtc).
// New types only, so TGL_VER stays 3.
enum : uint8_t { TGL_CLR_OK = 0, TGL_CLR_NO_ECU = 1, TGL_CLR_NO_RPM = 2, TGL_CLR_ENGINE_ON = 3, TGL_CLR_REFUSED = 4,
                 TGL_CLR_SIM = 5 };
struct __attribute__((packed)) TglClr {
  TglHead h;
  uint8_t res;                   // TGL_CLR_*
  uint8_t mem;                   // TGL_CLR_REFUSED: the ECU memory (1-3) that was not cleared
};

static inline uint32_t tglName(const char *s) {
  uint32_t h = 2166136261u;
  for (; *s; s++) { h ^= (uint8_t)*s; h *= 16777619u; }
  return h;
}
