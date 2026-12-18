#pragma once
// ESP-NOW link for a CYD dash screen (ThunderGauge Dash project, firmware/cyd_gauge_lcd).
// After every ECU reading the board broadcasts the same raw table bytes as /api/live (TglLive, at most ~5 a
// second, plus one every 0.5 s so the screen knows the board is there). The screen joins no Wi-Fi network, so it
// keeps working when a phone is on Bluetooth and the gauge Wi-Fi is off: the radio then stays in station mode on
// TGL_CHANNEL, connected to nothing, only for ESP-NOW.
// ECU side: fault codes are read only when the screen asks (TGL_DTC_REQ), with the same page reads as /api/dtc
// (0x74 current, 0x73 stored). The screen may ask to clear them (TGL_DTC_CLR, after the rider confirms on the
// screen): enClear() runs the same checks and frames as POST /api/dtc/clear (engine stopped only). Nothing else is
// ever written.
// GPS speed, position and time come from gps_link.h (the CYD draws its map and logs the track).
// Include after kline_tester.h, setup_wizard.h and gps_link.h. Call espnowRadio() after every Wi-Fi mode change and
// espnowLoop() from loop().
#include <esp_now.h>
#include <esp_wifi.h>
#include "tg_link_packet.h"

// transmit power of the gauge Wi-Fi and ESP-NOW (C3 super-minis misbehave at full power; link test 2026-12-10)
#define TG_TXP WIFI_POWER_11dBm      // was 8_5dBm; raised 2026-12-17 for range on the bike (test stability)
static const uint8_t EN_BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
bool enOk = false;
volatile bool enDtcWanted = false;
volatile bool enClrWanted = false;      // the screen asked to clear the fault codes
volatile bool enPowNew = false; TglPow enPowIn;     // power settings sent by the screen, applied in loop()
void powSet(uint8_t eco, uint8_t btAuto, uint8_t apMin);   // .ino
void powStatus(TglPow &m);                                 // .ino
void espnowNap();
uint32_t enName = 0;
// link test counters (USB log every 10 s while EN_DIAG): sends, sends the radio reported as failed, longest gap
// between espnowLoop() calls
#define EN_DIAG 0
extern bool powBtStopped, apOn;
volatile uint32_t enTxOk = 0, enTxBad = 0;
static void enSent(const esp_now_send_info_t *info, esp_now_send_status_t st) { if (st == ESP_NOW_SEND_SUCCESS) enTxOk++; else enTxBad++; }

static void enRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len < (int)sizeof(TglHead)) return;
  const TglHead *h = (const TglHead *)data;
  if (h->magic != TGL_MAGIC || h->ver != TGL_VER || h->name != enName) return;
  if (h->type == TGL_DTC_REQ) enDtcWanted = true;
  else if (h->type == TGL_DTC_CLR) enClrWanted = true;
  else if (h->type == TGL_POW_SET && len >= (int)sizeof(TglPow) && !enPowNew) { memcpy(&enPowIn, data, sizeof enPowIn); enPowNew = true; }
}

// ap = the gauge Wi-Fi is on (ESP-NOW goes out on the AP interface); off = station mode on the same channel
void espnowRadio(bool ap) {
  if (enOk) { esp_now_deinit(); enOk = false; }
  if (!ap) {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);               // power save turns naps on below, after esp_now_init()
    WiFi.setTxPower(TG_TXP);            // as apStart(): C3 super-minis misbehave at full power
    esp_wifi_set_channel(TGL_CHANNEL, WIFI_SECOND_CHAN_NONE);
  }
  enName = tglName(suSsid.c_str());
  if (esp_now_init() != ESP_OK) { logLine("ESP-NOW เริ่มไม่ได้ (จอ CYD จะไม่ได้ข้อมูล)"); return; }
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, EN_BCAST, 6);
  p.channel = 0;                        // the channel the radio is on
  p.ifidx = ap ? WIFI_IF_AP : WIFI_IF_STA;
  p.encrypt = false;
  esp_now_add_peer(&p);
  esp_now_register_recv_cb(enRecv);
  esp_now_register_send_cb(enSent);
  enOk = true;
  espnowNap();
}
// The radio stays awake in station mode, power save or not. Radio naps (WIFI_PS_MIN_MODEM, 50 ms awake of every
// 100) were tried for powEco: tested 2026-12-10, the CYD screen then got a packet every 10-60 s instead of every
// 0.5 s once the gauge Wi-Fi was off. Power save keeps the 80 MHz CPU, longer loop() naps, Wi-Fi and Bluetooth off.
extern uint8_t powEco; extern bool apOn;
void espnowNap() {
  if (!enOk || apOn) return;
  esp_wifi_set_ps(WIFI_PS_NONE);
}


static void enHead(TglHead &h, uint8_t type) { h.magic = TGL_MAGIC; h.ver = TGL_VER; h.type = type; h.name = enName; }
void enSendPow() {
  TglPow m = {};
  enHead(m.h, TGL_POW);
  powStatus(m);
  esp_now_send(EN_BCAST, (const uint8_t *)&m, sizeof m);
}

// same reads as apiDtc() in kline_tester.h (that copy is shared with the full build, so it stays untouched)
void enSendDtc() {
  TglDtc m = {};
  enHead(m.h, TGL_DTC);
  if (simOn) {                                   // simulated ride: no ECU to ask, report no codes
    m.ok = 1;
    esp_now_send(EN_BCAST, (const uint8_t *)&m, sizeof m);
    return;
  }
  if (!awake) awake = wakeAuto(false);
  int answered = 0;
  for (int pass = 0; pass < 2 && awake; pass++) {
    uint8_t q = pass == 0 ? 0x74 : 0x73;
    uint8_t &cnt = pass == 0 ? m.nCur : m.nMem;
    uint8_t (*arr)[2] = pass == 0 ? m.cur : m.mem;
    for (uint8_t page = 1; page <= 11; page++) {
      uint8_t r[32]; int n = readDtcPage(q, page, r, sizeof r);
      if (n < 0) continue;
      answered++;
      for (int off = 5; off + 1 < n - 1; off += 2) {
        if (r[off] == 0x00 || r[off] == 0xFF) continue;
        if (cnt < 10) { arr[cnt][0] = r[off]; arr[cnt][1] = r[off + 1]; }
        if (cnt < 255) cnt++;
      }
    }
  }
  m.ok = answered > 0;
  esp_now_send(EN_BCAST, (const uint8_t *)&m, sizeof m);
  logLine(String("จอ CYD ขอรหัสปัญหา: ") + (m.ok ? "ปัจจุบัน " + String(m.nCur) + " · ในประวัติ " + String(m.nMem) : String("อ่านไม่ได้")));
}

// clear the fault codes for the screen: the same checks and frames as apiDtcClear() in kline_tester.h (that copy is
// shared, so it stays untouched): ECU awake, a reading less than 2 s old, rpm 0, then memories 1-3 in turn.
// Answers TglClr, then sends the fault codes again so the screen shows what is left.
void enClear() {
  TglClr m = {};
  enHead(m.h, TGL_DTC_CLR_RES);
  if (simOn) m.res = TGL_CLR_SIM;
  else {
    lastApi = millis();                          // background reads stay off the line meanwhile
    if (!awake) awake = wakeAuto(false);
    if (!awake) m.res = TGL_CLR_NO_ECU;
    else if (liveLen < 2 || millis() - liveAt > 2000) m.res = TGL_CLR_NO_RPM;
    else if (liveData[0] || liveData[1]) m.res = TGL_CLR_ENGINE_ON;
    else {
      logLine("ลบรหัสปัญหาใน ECU (เจ้าของกดจากจอ CYD)");
      for (uint8_t mem = 1; mem <= 3; mem++) {
        int st = -1; uint32_t t0 = millis();
        do {
          st = clearDtcMem(mem);
          if (st == 1) delay(100);
        } while (st == 1 && millis() - t0 < 5000);
        lastApi = millis();
        if (st != 0) {
          logLine("  ✗ ลบรหัส ช่อง " + String(mem) + (st < 0 ? " ไม่สำเร็จ" : " ECU ตอบสถานะ " + String(st)));
          m.res = TGL_CLR_REFUSED; m.mem = mem;
          break;
        }
        logLine("  ✓ ลบรหัส ช่อง " + String(mem) + " แล้ว");
      }
    }
  }
  static const char *const WHY[] = {"", "ECU ไม่ตอบ", "ยังอ่านรอบเครื่องไม่ได้", "เครื่องยังติดอยู่", "ECU ไม่ยอมลบ", "โหมดจำลอง"};
  if (m.res != TGL_CLR_OK) logLine(String("จอ CYD ขอลบรหัส: ไม่ได้ลบ (") + WHY[min((int)m.res, 5)] + ")");
  esp_now_send(EN_BCAST, (const uint8_t *)&m, sizeof m);
  enSendDtc();
}

// GPS details (satellites, DOP, altitude) for the CYD's GPS tab
void enSendGps() {
  TglGps m = {};
  enHead(m.h, TGL_GPS);
  m.fixQ = gpsFixQ; m.fixType = gpsFixType; m.used = gpsSats; m.view = gpsView;
  m.hdop100 = (uint16_t)min(gpsHdop * 100, 9999.0f); m.pdop100 = (uint16_t)min(gpsPdop * 100, 9999.0f);
  m.altCm = (int32_t)lroundf(gpsAlt * 100);
  uint32_t now = millis();
  for (auto &t : gpsSatTab) {
    if (!t.at || now - t.at > 5000 || m.n >= TGL_SATS) continue;
    TglSat &o = m.sat[m.n++];
    o.sys = t.sys; o.prn = t.prn; o.elev = t.elev; o.az2 = t.az / 2; o.snr = t.snr;
    o.used = t.usedAt && now - t.usedAt < 3000;
  }
  esp_now_send(EN_BCAST, (const uint8_t *)&m, sizeof m);
}

void espnowLoop() {
#if EN_DIAG
  {
    static uint32_t prev = 0, gapMax = 0, logAt = 0, calls = 0, errs = 0;
    uint32_t t = millis();
    if (prev && t - prev > gapMax) gapMax = t - prev;
    prev = t; calls++;
    if (t - logAt >= 10000) {
      uint8_t ch = 0; wifi_second_chan_t sc; esp_wifi_get_channel(&ch, &sc);
      wifi_ps_type_t ps = WIFI_PS_NONE; esp_wifi_get_ps(&ps);
      Serial.printf("[en] %lus %.0fC ok %lu bad %lu ch %u mode %d ps %d ap %d bt %d gapmax %lu ms loops %lu en %d\n", (unsigned long)(t / 1000), temperatureRead(),
                    (unsigned long)enTxOk, (unsigned long)enTxBad, ch, (int)WiFi.getMode(), (int)ps, (int)apOn, (int)!powBtStopped, (unsigned long)gapMax, (unsigned long)calls, (int)enOk);
      enTxOk = enTxBad = 0; gapMax = 0; calls = 0; logAt = t;
    }
  }
#endif
  if (!enOk) return;
  static uint32_t gpsSentAt = 0;
  if (gpsSeen && millis() - gpsSentAt >= 1000) { gpsSentAt = millis(); enSendGps(); }
  static uint32_t sentAt = 0, sentLive = 0;
  uint32_t now = millis();
  if (enClrWanted) { enClrWanted = false; enDtcWanted = false; enClear(); }   // enClear() sends the codes too
  if (enDtcWanted) { enDtcWanted = false; enSendDtc(); }
  static uint32_t powAt = 0;
  if (enPowNew) { powSet(enPowIn.eco, enPowIn.btAuto, enPowIn.apMin); enPowNew = false; powAt = 0; }
  if (now - powAt >= 2000) { powAt = now; enSendPow(); }
  if ((liveLen && liveAt != sentLive) || now - sentAt >= 500) {
    TglLive m = {};
    enHead(m.h, TGL_LIVE);
    m.awake = awake;
    m.lt = LIVE_TABLE; m.ot = O2_TABLE;
    m.dn = min(liveLen, (int)sizeof m.d); m.on = min(o2Len, (int)sizeof m.o); m.sn = min(stLen, (int)sizeof m.s);
    m.age = liveLen ? (uint16_t)min(now - liveAt, (uint32_t)65535) : 65535;
    memcpy(m.d, liveData, m.dn); memcpy(m.o, o2Data, m.on); memcpy(m.s, stData, m.sn);
    m.gps = (gpsSeen ? 1 : 0) | (gpsFix ? 2 : 0);
    m.sats = gpsSats;
    m.kmh10 = (uint16_t)min(gpsKmh * 10 + 0.5f, 65535.0f);
    m.latE7 = gpsLatE7; m.lonE7 = gpsLonE7;
    m.course10 = (uint16_t)(gpsCourse * 10 + 0.5f);
    m.utc = gpsUtc; m.date = gpsDate;
    esp_now_send(EN_BCAST, (const uint8_t *)&m, sizeof m);
    sentAt = now; sentLive = liveAt;
  }
}
