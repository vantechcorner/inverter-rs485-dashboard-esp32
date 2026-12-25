# Inverter RS485 dashboard — ESP32

Local dashboard for a hybrid inverter. The ESP32 reads the inverter over RS485 and draws the same Simple / Full / HA / Synk UI used by the MQTT client dashboards.

Phase 1 targets **Waveshare ESP32-S3-Touch-LCD-5B** (1024×600, GT911, onboard RS485). The first supported profile is **Deye SG05/SG06**. LuxPower and PowMr appear in the setup list and stay disabled until their register maps are verified.

This firmware is a local RS485 master and display. JK BMS support is planned for a later phase.

Field-tested on 2026-12-25 with a live Deye inverter: Wi-Fi, RS485, Synk, HA, and the SoftAP setup portal.

<p>
  <img src="docs/images/synk-dashboard.jpg" alt="Synk power-flow dashboard on ESP32-S3-Touch-LCD-5B" width="480">
  <img src="docs/images/ha-dashboard.jpg" alt="HA energy-distribution dashboard on ESP32-S3-Touch-LCD-5B" width="480">
</p>

## Hardware

| Item | Note |
|------|------|
| Board | ESP32-S3-Touch-LCD-5B, 16 MB flash, 8 MB octal PSRAM |
| RS485 | GPIO44 TX, GPIO43 RX, SP3485, automatic direction |
| Console | USB Serial/JTAG. UART0 is used by RS485 |
| Deye link | Slave 1, 9600 8N1 |

## UI modes

| Mode | Purpose |
|------|---------|
| **Simple** | Compact home overview |
| **Full** | Detailed PV / battery / grid / load |
| **HA** | Home-Assistant-style energy distribution |
| **Synk** | Sunsynk-style power-flow diagram |

## Setup portal

If NVS has no Wi-Fi SSID, or Setup is requested, the board starts open SoftAP `Inv-S3-XXXX` and a portal at [http://192.168.4.1](http://192.168.4.1).

<img src="docs/images/setup-portal.jpg" alt="Inverter S3 Setup portal on a phone" width="220">

The form saves:

- Wi-Fi SSID and password
- Inverter profile
- RS485 slave ID, default 1
- Baud, default 9600

The dashboard keeps polling RS485 while the portal is open. Re-enter setup with the Setup button or by tapping the clock 5 times.

## Register maps

Deye SG05/SG06 holding-register addresses, scales, and write-map placeholders live in [`components/inverter_profiles/maps/`](components/inverter_profiles/maps/). Edit that folder to add a metric or a new inverter profile.

## Build

ESP-IDF 5.5.x:

```powershell
cd D:\Github\inverter-rs485-dashboard-esp32
idf.py set-target esp32s3
idf.py build
```

## Flash prebuilt image

```powershell
esptool.py --chip esp32s3 -p COMx -b 460800 write_flash --flash_mode dio --flash_freq 80m --flash_size 16MB 0x0 firmware/inverter-rs485-dashboard-esp32-full.bin
```

See [`firmware/README.md`](firmware/README.md) for file names and hashes.

## MQTT

This board reads the inverter directly. If you need an MQTT client path, use:

- RS485 / MQTT publisher: [deye-sg06-inverter-rs485-monitor](https://github.com/vantechcorner/deye-sg06-inverter-rs485-monitor)
- MQTT dashboard: [deye-mqtt-dashboard-p4-7](https://github.com/vantechcorner/deye-mqtt-dashboard-p4-7)

## Later phases

- Phase 2: publish MQTT telemetry for MQTT clients.
- Phase 3: JK BMS over BLE, or UART only if BLE leaves too little memory.
