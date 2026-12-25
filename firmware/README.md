# Prebuilt firmware

Build of 2026-12-25 for ESP32-S3-Touch-LCD-5B. Field-tested on hardware.

| File | Use |
|------|-----|
| `inverter-rs485-dashboard-esp32-full.bin` | Merged image, flash at `0x0` |
| `inverter-rs485-dashboard-esp32-app.bin` | App only, flash at `0x10000` |

```powershell
esptool.py --chip esp32s3 -p COMx -b 460800 write_flash --flash_mode dio --flash_freq 80m --flash_size 16MB 0x0 firmware/inverter-rs485-dashboard-esp32-full.bin
```
