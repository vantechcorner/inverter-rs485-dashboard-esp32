# Inverter register maps

Each supported inverter keeps its Modbus holding-register map in this folder.

| File | Profile |
|------|---------|
| `deye_sg05_sg06.c` | Deye SG05/SG06, slave 1, 9600 8N1 |

`inverter_profile.c` only polls the tables. To change an address, scale, or unit, edit the map file.

## Add a read register

Append one row to `*_read_regs[]`:

```c
{.addr = 154, .metric = METRIC_INV_V, .scale = 0.1f, .offset = 0.0f, .name = "inverter_voltage", .unit = "V"},
```

`metric` must already exist in `telemetry.h`. The poller converts every row as `(int16_t)raw * scale + offset`.

## Add a write register

This firmware does not write the inverter yet. `*_write_regs` is `NULL` and `*_write_reg_count` is `0`. When a write is verified, replace that with a real table and point the write helper at it. Confirm the address on the exact model.

## Add a new inverter profile

1. Copy `deye_sg05_sg06.c` / `.h` to a new map.
2. Fill read (and later write) tables from a field-checked register list.
3. Add the map source to `CMakeLists.txt`.
4. Call the map from `inverter_profile_poll()` and mark the profile `supported = true`.
