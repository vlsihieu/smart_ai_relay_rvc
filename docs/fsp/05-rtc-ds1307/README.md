# 05 — RTC DS1307 (external real-time clock over I2C)

Full doc: [`../../modules/05-rtc-ds1307.md`](../../modules/05-rtc-ds1307.md) · Index: [`../README.md`](../README.md)

## Short summary

Date/time read/write, Unix-time conversion and 56 bytes of battery-backed
NVRAM (DS1307 registers `0x08–0x3F`) on top of the FSP I2C master, with
per-transaction timeouts (100 ms default). This is the **external DS1307 chip**
— not the RA6M5 internal RTC peripheral. Strict BCD decode, CH (clock-halt)
bit and 12 h/24 h handling let the service distinguish "no battery / never set"
from a bus fault.

- Source: `src/drivers/rtc/r_rtc.c/.h`; service `src/services/timer/`
- Module ID: `MOD-RTC` · Traceability: BUG-008/009/010, CFG-001; OPEN-006

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | I2C master **`g_i2c_master`** — peripheral IIC1, `channel = 1` |
| Rate | `I2C_MASTER_RATE_STANDARD` — actual calculated **99,602 Hz**, duty 49% (brl=22, brh=21, cks=1, per the generated `g_i2c_master_extend` comment) |
| Slave address | `0x68`, 7-bit mode |
| Timeout | Short mode, SCL-low timeout enabled |
| Interrupts | RXI/TXI/TEI/ERI @ IPL 12 |
| DTC | None |
| Callback in Configurator | **`NULL`** (CFG-001) — the driver registers its own static callback `r_rtc_i2c_callback` via `R_IIC_MASTER_CallbackSet` after opening the bus |
| Pins | SDA = P511 (`MIKROBUS_SDA_ARDUINO_SDA`), SCL = P512 (`MIKROBUS_SCL_ARDUINO_SCL`), peripheral IIC, drive MID |

The DS1307 SQW/INT output is **not routed** to the MCU, so timekeeping is
purely polled (runtime polls at 1 Hz; 3 consecutive failures → invalid clock,
E102) — there is no RTC alarm interrupt.

## Notes

- Since BUG-010 the driver rejects any instance other than `g_i2c_master`
  instead of silently opening the wrong bus.
- On timeout the driver aborts the bus and clears flags (BUG-008) so the next
  transaction does not fail with `FSP_ERR_IN_USE`.
- **OPEN-006 (service layer):** the fallback-time seeding does not write its
  SRAM magic, so the seeded time resets after every reboot — fix belongs in
  `r_rtc_service.c`, not in this driver.
