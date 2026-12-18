#pragma once
// Bench simulation (no bike): GET /api/sim?on=1 fills the live ECU buffers (table 0x17, O2 table 0x20, status 0xD1)
// with a simulated Wave 110i ride instead of reading the K-Line, so /api/live, the phone page and the CYD screen
// (ESP-NOW) all get moving numbers. /api/sim?on=0 or a reboot = back to the real ECU. Off at every boot.
// The K-Line is not touched while it runs (klineLoop is skipped), so nothing is ever sent to an ECU.
// Same ride loop as the CYD's own demo: key-on, cold fast idle, then 22 s laps of pull-away, cruise in closed loop,
// full throttle (open loop), decel fuel cut and idle in neutral. GPS stays real (gps_link.h).
// Include after kline_tester.h; call simRoutes() in setup() and simLoop() from loop().
bool simOn = false;
struct { uint32_t t0, last; float rpm, eot, batt, trimT; } sm;

void simStart(bool on) {
  if (on == simOn) return;
  simOn = on;
  sm = {millis(), millis(), 0, 34, 12.3f, 0};
  if (!on) { awake = false; liveLen = o2Len = stLen = 0; }   // real reads wake the ECU again by themselves
  logLine(on ? "โหมดจำลอง: เปิด (ข้อมูล ECU เป็นค่าจำลอง ไม่ได้อ่านจากรถ)" : "โหมดจำลอง: ปิด → กลับไปอ่าน ECU จริง");
}

void simLoop() {
  if (!simOn) return;
  uint32_t now = millis();
  if (now - sm.last < 200) return;                 // ~5 readings a second, like the real K-Line loop
  float t = (now - sm.t0) / 1000.0f, dt = (now - sm.last) / 1000.0f;
  sm.last = now;
  float tps = 0, target = 0;
  bool running = t >= 2.5f;
  float idle = sm.eot < 60 ? 1850 : 1450;
  float lt = running ? fmodf(t - 2.5f, 22.0f) : -1;
  bool inGear = false;
  if (!running) { tps = 0; target = 0; }
  else if (t < 9 || lt < 3) { tps = 0; target = idle; }
  else if (lt < 6) { tps = 40 + (lt - 3) * 6; target = 2000 + (lt - 3) * 1700; inGear = true; }
  else if (lt < 8) { tps = 55; target = 4300 + (lt - 6) * 1500; inGear = true; }
  else if (lt < 14) { tps = 17 + 3 * sinf(lt); target = 5000; inGear = true; }
  else if (lt < 16) { tps = 96; target = 5000 + (lt - 14) * 1900; inGear = true; }
  else if (lt < 19) { tps = 0; target = 8800 - (lt - 16) * 1900; inGear = true; }
  else { tps = 0; target = idle; }
  sm.rpm += (target - sm.rpm) * min(1.0f, dt * (target > sm.rpm ? 4.0f : 2.5f));
  if (!running) sm.rpm = 0;
  float rpm = max(0.0f, sm.rpm + (running ? 25 * sinf(t * 31) : 0));
  float hot = 95 + (tps > 70 ? 15 : 0);
  if (running) sm.eot += (hot - sm.eot) * dt * 0.035f;
  sm.batt += ((running && rpm > 1800 ? 13.4f : running ? 12.9f : 12.3f) - sm.batt) * dt * 2;
  bool cut = tps < 3 && rpm > 3000, open = tps >= 30 || sm.eot < 65;
  float igt = !running ? 0 : constrain(tps < 5 && rpm < 2200 ? 10 : 13 + rpm / 1000 * 2.7f - tps * .09f, 8, 38);
  float inj = !running || cut ? 0 : tps < 5 ? (rpm < 2200 ? 1.45f : 1.05f) : constrain(1.25f + tps * .022f + rpm / 1000 * .07f + (tps >= 30 ? .35f : 0), .9f, 4);
  float o2 = cut ? 0.04f : open ? 0.82f + 0.04f * sinf(t * 7) : 0.45f + 0.38f * sinf(t * 2 * PI * 1.1f);
  float trim = 2.5f + 4 * sinf(t * 0.7f);
  // raw bytes as the Wave 110i sends them (decode in ecu_board.py / the CYD)
  uint8_t d[19];
  memset(d, 0, sizeof d);
  uint16_t r = (uint16_t)rpm, ij = (uint16_t)(inj * 200);
  d[0] = r >> 8; d[1] = r & 255;
  d[2] = (uint8_t)constrain((0.45f + tps * 0.035f) * 51, 0, 255);            // TPS volts
  d[3] = (uint8_t)constrain(tps * 1.6f, 0, 255);                             // throttle %
  d[4] = (uint8_t)constrain((3.4f - sm.eot * 0.028f) * 51, 0, 255);          // ECT volts
  d[5] = (uint8_t)constrain(sm.eot + 40, 0, 255);                            // engine temp
  d[6] = d[7] = d[8] = d[9] = 0xFF;                                          // no IAT / MAP on this bike
  d[10] = (uint8_t)(sm.batt * 10);
  d[11] = ij >> 8; d[12] = ij & 255;
  d[13] = (uint8_t)constrain((igt + 64) * 2, 0, 255);
  d[14] = sm.eot < 60 ? 1 : 0;
  keepLive(d, sizeof d);
  o2Data[0] = running && t > 6 ? (uint8_t)constrain(o2 * 51, 0, 61) : 200;  // > 61 = sensor not ready
  o2Data[1] = !running || open || cut ? 128 : (uint8_t)constrain(128 + trim * 1.28f, 0, 255);
  o2Data[2] = 0; o2Len = 3;
  memset(stData, 0, 6);
  stData[0] = running && !inGear ? 1 : 0;                                    // neutral switch
  stData[4] = t < 2.5f || running ? 1 : 0;                                   // fuel pump
  stLen = 6;
  awake = true;
}

void simRoutes() {
  server.on("/api/sim", []() {
    if (server.hasArg("on")) simStart(server.arg("on") == "1");
    sendJson(String("{\"sim\":") + (simOn ? "true" : "false") + "}");
  });
}
