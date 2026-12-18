# Thunder Gauge Lite

![Wiring: ESP32-C3 + K-Line module, powered from the bike's USB socket](wiring-lite-usb.png)

> **Educational project.** Thunder Gauge is made for learning how a motorcycle ECU works: what each sensor reads, how the ECU reacts, and why. It is not a commercial product or a certified diagnostic tool. Use it at your own risk, and don't watch the phone while riding.
>
> โปรเจคนี้ทำขึ้นเพื่อการศึกษา: เรียนรู้ว่ากล่อง ECU ทำงานอย่างไร เซ็นเซอร์แต่ละตัววัดอะไร และ ECU ตอบสนองอย่างไร ไม่ใช่สินค้าเชิงพาณิชย์หรือเครื่องมือวินิจฉัยที่ได้รับการรับรอง ผู้ใช้รับความเสี่ยงเอง และอย่าดูมือถือขณะขับขี่

Version 0.10-beta (Bluetooth app). Boards on 0.9-beta need one USB flash to update: see "Updating a board from 0.9-beta" below.

A phone dashboard for the Honda Wave 110i, made for learning how the ECU works. An ESP32-C3 reads the ECU over K-Line and serves the gauge page over its own Wi-Fi. Optional GPS module (ATGM336H or another NMEA 9600 module, TX → GPIO0) for road speed, position and time, and an optional handlebar screen (ThunderGauge Dash, a 2.8" CYD, github.com/tn-nonthawat/thunder-gauge-dash) that gets the data over ESP-NOW. No motion sensor.

Sensors tab: every reading the ECU sends, by importance (rpm, engine temp, battery, throttle, O2, injection mode, fuel pump, fuel trim, injection time, ignition, MAP, IAT, raw sensor volts). MAP and IAT show only on bikes whose ECU sends them (not the Wave 110i).

New in 0.10-beta (checked on the bench, not yet on a ride): a Bluetooth phone app for Android (Chrome) and iPhone (Bluefy browser). The board talks to the app over Bluetooth instead of Wi-Fi, and the app uses the phone's own GPS for road speed (the Wave 110i ECU sends none), so the speed dial, the gear number and the timer tab work. See "Bluetooth app" below.

The ECU side reads only, with one exception you start yourself: clearing stored fault codes (fault-code tab → ลบรหัสในประวัติ → confirm; only with the engine stopped and the key on). Clearing a code does not fix its cause: if the fault is still there, the code comes back. The firmware never writes to the ECU's program or maps.

## Files

| Path | What it is |
|---|---|
| `firmware/thunder-gauge-lite.bin` | Ready-made firmware (newest build, 2026-12-18: GPS module, CYD screen link, clear fault codes), for updating a board from a phone. Boards still on 0.9-beta need the USB flash first |
| `firmware/thunder_gauge_lite/` | Firmware source (Arduino). `page_gz.h` is the gauge page, built by `mk_budget.py` |
| `source/smart-gauge-demo.html` | Gauge page source (opens on its own as a simulated demo) |
| `source/ecu_board.py`, `source/kline_card.*` | Turn the demo into the board page (real ECU data) |
| `source/mk_budget.py` | Builds the board page into `firmware/thunder_gauge_lite/page_gz.h` |
| `app/` | The Bluetooth phone app (built by `mk_budget.py`), to be served over https, e.g. GitHub Pages |
| `firmware/thunder_gauge_lite/ble_link.h`, `tg_server.h` | Bluetooth link: the same requests as over Wi-Fi, carried over BLE |
| `firmware/thunder_gauge_lite/gps_link.h` | GPS module on GPIO0 (NMEA): speed, position, time, satellites |
| `firmware/thunder_gauge_lite/espnow_link.h`, `tg_link_packet.h` | ESP-NOW link to the CYD handlebar screen (`tg_link_packet.h` must match the screen's copy) |
| `firmware/thunder_gauge_lite/sim_ride.h` | Simulated ride, for trying the page and the screen without a bike |
| `firmware/thunder_gauge_lite/partitions.csv` | Flash layout with room for Bluetooth (two 1.75 MB app slots) |
| `wiring-lite-usb.png` | Wiring: ESP32-C3 + K-Line module, powered from the bike's USB socket |

## Install / update from an Android phone

1. On the phone, download the firmware: [thunder-gauge-lite.bin (v0.10-beta)](https://github.com/tn-nonthawat/thunder-gauge/releases/download/v0.10-beta/thunder-gauge-lite.bin). Older and newer versions are on the [Releases](https://github.com/tn-nonthawat/thunder-gauge/releases) page.
2. Turn the key on, join the Wi-Fi `ThunderGauge-Lite` (no password on a new board; it has the one you set in the setup page after that). If Android says the network has no internet, choose to stay connected.
3. Open `http://192.168.4.1/update` in the browser (or System tab → อัปเดตเฟิร์มแวร์), pick the .bin and upload.
4. The board restarts by itself. If the upload breaks off, the old firmware keeps running.

The first install on a new board goes over USB: Arduino IDE → open `firmware/thunder_gauge_lite/thunder_gauge_lite.ino` → board "ESP32C3 Dev Module", USB CDC On Boot enabled, Partition Scheme "Minimal SPIFFS (1.9MB APP with OTA)" → Upload. After that, updates can go over Wi-Fi as above (or over Bluetooth from the app). On first start the board opens a setup page (name, Wi-Fi name and password, Bluetooth PIN).

### Updating a board from 0.9-beta

The Bluetooth firmware (about 1.5 MB) no longer fits the old 1.25 MB app slot, so 0.10-beta uses a new flash layout (`firmware/thunder_gauge_lite/partitions.csv`: two 1.75 MB app slots). The flash layout can only change over USB. Uploading the 0.10-beta .bin on the `/update` page of a 0.9-beta board fails (the file is bigger than the old slot), and the board keeps running 0.9-beta.

1. Note your settings first (bike name, Wi-Fi name and password): this one update erases them.
2. Connect the board to a computer with a USB cable.
3. Arduino IDE → open `firmware/thunder_gauge_lite/thunder_gauge_lite.ino` (keep `partitions.csv` in the same folder) → board "ESP32C3 Dev Module", USB CDC On Boot "Enabled", Partition Scheme "Minimal SPIFFS (1.9MB APP with OTA)" → Upload.
4. The board starts with the setup page: join the Wi-Fi `ThunderGauge-Lite` (no password now) and set it up again, or connect from the Bluetooth app.

After this, every later update goes over Wi-Fi or Bluetooth again, without a computer.

## Building it yourself

After editing the page, rebuild `page_gz.h` (Python 3, run in `source/`):

    python mk_budget.py smart-gauge-demo.html thunder-lite-demo.html ../firmware/thunder_gauge_lite

This also rebuilds the Bluetooth app in `app/`. Then compile `firmware/thunder_gauge_lite/thunder_gauge_lite.ino` in the Arduino IDE (Sketch → Export Compiled Binary gives the .bin).

Wave 110i ECU: engine data is in table 0x17, O2 in 0x20, neutral switch and fuel pump in 0xD1. The ECU reports no MAP, IAT or speed.

## Bluetooth app (Android and iPhone, beta)

Why: the board's own page is plain http (`192.168.4.1`), and Chrome does not let such a page use the phone's GPS or Bluetooth. The app is the same gauge page served over https, so it may use both.

<img src="app/qr.png" width="160" alt="QR code: the Thunder Gauge app">

1. On the phone (Android, Chrome), open the app once with internet: https://tn-nonthawat.github.io/thunder-gauge/app/ (also linked from the gauge's Wi-Fi page, Settings → แอปบลูทูธ). Chrome can add it to the home screen; after that it also opens with no internet.
2. Turn the key on, tap "เชื่อมต่อ" and pick the gauge. A new board has no PIN and no Wi-Fi password, so nothing to type. The setup page then opens inside the app: set your own Wi-Fi password and Bluetooth PIN there, or later (the app keeps reminding you until you do; once a PIN is set, each phone asks for it once).
3. Allow location so the app can read the speed from the GPS.

Once the app is connected, the board turns its Wi-Fi off by itself (unless a phone is on the Wi-Fi). Nothing to choose: Wi-Fi users who never open the app keep Wi-Fi as before.

- Speed comes from the phone's GPS, about once a second: fine for the dial and comparing runs on your own bike, less exact than a GPS module.
- Everything else works as over Wi-Fi: settings, shared screen layout, fault codes, the scan card, firmware update (Settings → อัปเดตเฟิร์มแวร์, over Bluetooth, takes a few minutes).
- Need the Wi-Fi page again (a second phone)? In the app: Settings → บลูทูธ · GPS มือถือ → turn the board's Wi-Fi on, or press BOOT briefly. It turns itself off after 10 minutes with nobody on it.
- iPhone: Safari and Chrome on iPhone have no Web Bluetooth. Open the app in the free **Bluefy** browser (App Store) instead: connecting, GPS speed and the shared screen setup work there (checked on the bench). Live data arrives about once a second on iPhone (Bluefy passes Bluetooth data to the page slowly), faster on Android. Without Bluefy, use the Wi-Fi page (no speed).
- Only one phone at a time can be connected over Bluetooth. When another phone connects, it takes over.
- The screen setup (theme, card layout, dial faces) is kept on the board, so every phone shows the same screen: change it on one phone, and the next phone that connects gets it.
- Holding BOOT for 3 s also makes the board forget paired phones.

## Which bikes work

Only one bike has been tested with this project. Not every Wave works.

| Status | Bikes |
|---|---|
| Tested on a real bike | Honda Wave 110i (2012), ECU table 0x17 |
| Likely to work (tested by other projects, not by us) | Wave 110i other years and Wave 125i with fuel injection (table 0x17); Air Blade 125 2023 (table 0x17, coolant temp in data byte 9); CBR600RR 2005 (table 0x10) |
| Experimental | Other Honda PGM-FI bikes with the red 4-pin K-Line connector (Click, PCX, Scoopy-i, MSX, Wave 125i LED...). The board tries tables 0x17, 0x67, 0x10, 0x11, 0x13, 0x60, 0x61, 0x63 and uses the first one that answers. |
| Will not work | Carburettor bikes (no ECU) and bikes with CAN bus |

How to check a bike:

1. It is fuel-injected ("i" or PGM-FI on the bike).
2. It has the red 4-pin diagnostic connector.
3. With the board connected and the key on, Settings → "เพิ่มรุ่นรถ" shows which table the ECU answered (0x17 on the Wave 110i).

If your bike is not on the list, the "เพิ่มรุ่นรถ" card can run a scan of the ECU tables (read only). Send the result as a [GitHub issue](https://github.com/tn-nonthawat/thunder-gauge/issues/new) (bike model and year, plus the scan text) so the bike can be added.

## Credits

The table layouts for other models come from facts published by these projects (no code was copied):

- [oJudgeStore/SmartGauge_for_Honda](https://github.com/oJudgeStore/SmartGauge_for_Honda)
- [andreibaw/Honda_K-Line_KWP2000](https://github.com/andreibaw/Honda_K-Line_KWP2000)
- [quangvd917/ab125-kline](https://github.com/quangvd917/ab125-kline)
