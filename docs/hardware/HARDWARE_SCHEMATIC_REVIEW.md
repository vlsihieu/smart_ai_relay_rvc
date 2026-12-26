# Hardware Schematic Review - Smart Relay v2 (RA6M5)

- Date: 2026-12-22
- Input files:
  - `Smart_Relay_v2.pdf` (4 pages: Input_Output, MCU_Peripherals, Power_Supply)
  - `Smart_Relay_Display_v1.pdf` (2 pages: LCD + 7 buttons + BOM)
- Scope: review schematic/BOM against firmware requirements for PLC/relay controller, storage, WDT, HMI, Web/Wi-Fi/OTA.
- Trace IDs: `HW-REV-001..020` (referenced from `IMPLEMENTATION_CHECKLIST.md`, source comments where relevant).

## 1. Verdict

- **Can be used as a mini PLC / smart relay controller (12 DI, 8 relay DO, HMI, Wi-Fi, RS485, USB): YES** from architecture standpoint.
- **Can be called a complete industrial PLC immediately: NO.** Several hardware issues must be fixed/verified before bring-up and production:
  1. Reset/WDT IC `BD37B34FVM-CTR` (3.4 V detector) is powered from the 3.3 V rail -> MCU may stay held in reset (release threshold ~3.52 V).
  2. `DS1307ZN+` is powered from 3.3 V, but datasheet requires 4.5-5.5 V.
  3. 24 V input buck `FR9863FS9` max recommended VIN = 28 V (abs max 30 V), while `SMBJ30A` clamps much higher and there is no reverse-polarity protection.
  4. No external EEPROM/QSPI/OSPI flash on schematic; only RA6M5 internal 8 KB Data Flash + 2 MB Code Flash.
  5. Current FSP pin config is for RA6M5 EK board, not this board; multiple conflicts with X1-X12 and missing WDT pins.
  6. No analog input/output conditioning, no hardware E-stop/safety relay, relay outputs are SPST-NO with shared `COM_OUT`.
  7. External hardware WDT is enabled by default (pull-up) with ~0.2 s timeout; firmware currently does not configure/feed it.

## 2. Key components and architecture

| Block | Component | Notes |
|---|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, 176-LQFP) | Cortex-M33 up to 200 MHz, 2 MB Code Flash, 8 KB Data Flash, 512 KB SRAM, 24 MHz XTAL + 32.768 kHz XTAL |
| Power input | 24 V via Fuse1 5 A, `SMBJ30A`, EMI filter `EMI-ACM1211-801`, 330 uF/50 V | No reverse-polarity protection; transient margin weak for 24 V industrial rail |
| Buck rails | 3 x `FR9863FS9` (12 V, 5 V, 3.3 V) + `AMS1117-5` isolated 5 V | 3.3 V set by 45.3 K / 10 K -> ~3.30 V |
| Field inputs | 12 x `PS2805-4` optocoupler (4-ch each) | Isolated, active-low into MCU, shared `COM_IN` |
| Relay outputs | 8 x `PS2805-4` -> `ULN2803ADWR` -> 8 x `APAN3112` 12 V relay | Isolated drive, 1N4148 flyback + LED per coil, SPST-NO 5 A 250 VAC, shared `COM_OUT` |
| Reset / WDT | `BD37B34FVM-CTR` | 3.4 V voltage detector + WDT, CRC/CTW = 100 nF (tD ~69 ms, tWH ~200 ms), open-drain reset |
| RTC | `DS1307ZN+` + CR2032 backup | Powered from 3.3 V (out of datasheet spec) |
| RS485 | `ISO1500DBQR` isolated transceiver | Isolated 5 V, `SM712` TVS, 120 R termination |
| Wi-Fi | `CJM410` | UART + USB (ART mode), mode straps JP3/JP4 |
| HMI | 2.8" ILI9341 SPI TFT + XPT2046 touch + 7 buttons | Touch on SPI_B via bit-bang; backlight tied to 3.3 V (no PWM dimming) |
| AI module | 4-pin XH connector on UART (P613/P614) | 3.3 V supply, UART only |
| USB | 3 x USB-C: MCU FS, MCU HS, CJM410 USB | No dedicated ESD protection arrays visible |
| Storage | None external | RA6M5 internal 8 KB Data Flash only |

## 3. Pin map vs current firmware (HW-REV-001)

Schematic pin mapping from `Smart_Relay_v2.pdf` page 3 netlist/U11:

| Signal | MCU pin | Port | Current firmware/config |
|---|---|---|---|
| X1 | 176 | P511 | `r_iopin.h` fallback says P513 (wrong) |
| X2 | 175 | P512 | EK config uses IIC1 SCL (conflict) |
| X3 | 174 | P513 | `r_iopin.h` fallback says P511 (wrong) |
| X4 | 173 | P805 | ok (not defined in generated pin cfg) |
| X5 | 166 | P003 | EK config = ARDUINO_A3 (conflict) |
| X6 | 165 | P004 | EK config = SW2 (conflict) |
| X7 | 164 | P005 | EK config = SW1 (conflict) |
| X8 | 163 | P006 | EK config = LED1 (conflict) |
| X9 | 130 | P102 | EK config = OSPI_SIO1 (conflict) |
| X10 | 129 | P103 | EK config = OSPI_SIO6 (conflict) |
| X11 | 128 | P104 | EK config = OSPI_DQS (conflict) |
| X12 | 127 | P105 | EK config = OSPI_SIO5 (conflict) |
| Y1 | 53 | P203 | ok |
| Y2 | 54 | P202 | ok |
| Y3 | 55 | P313 | ok |
| Y4 | 56 | P314 | ok |
| Y5 | 70 | P908 | ok |
| Y6 | 71 | P907 | ok |
| Y7 | 72 | P906 | ok |
| Y8 | 73 | P905 | ok |
| WDT_EN (INH) | 50 | P206 | not configured in FSP; R78 10K pull-up to 3.3 V -> WDT ON by default |
| WDT_CLK | 51 | P205 | not configured in FSP; R79 10K pull-down |
| RS485 TXD3 | 76 | P310 | matches `RS485_1_TXD3` |
| RS485 RXD3 | 77 | P309 | matches `RS485_1_RXD3` |
| RS485 CTL | 75 | P311 | matches `RS485_DE` |
| RTC SCL / SDA | 1 / 2 | P400 / P401 | IIC0 pins; verify generated FSP I2C config |
| LCD SPI_C | - | P406 (SSLA3), P700-P704 | matches current config |
| Touch SPI_B | - | P109-P112, P301 (IRQ) | matches current config |
| Buttons | - | P113, P114, P115, P609, P610, P611, P800 | matches current config |
| Wi-Fi UART | 145 / 146 | P505 / P506 | matches current config |
| AI UART | 105 / 104 | P614 / P613 | net labels `TXD2/RXD2` but pins are SCI7 TXD7/RXD7 |

Actions:
- Rewrite FSP pin config for this custom board; remove unused EK Arduino/PMOD/OSPI/Ethernet/IIC1 settings.
- Fix `r_iopin.h` fallback X1/X3 swap.
- Configure P205/P206 WDT pins in FSP and initialize them early.

## 4. Power supply review (HW-REV-002/003)

- 24 V input: Fuse1 5 A, `SMBJ30A`, common-mode choke, 330 uF/50 V.
- Buck converters `FR9863FS9`: recommended VIN 4.5-28 V, absolute max 30 V. 24 V industrial rail +10% = 26.4 V is close to max; inductive transients can exceed 30 V before `SMBJ30A` clamps (~48 V). Recommend front-end 40-60 V-rated buck or surge stopper/TVS with lower clamping and verify 24 V tolerance (18-30 V).
- No reverse-polarity protection on 24 V input. Add P-MOSFET/diode/bridge or keyed connector if field wiring may be reversed.
- 3.3 V rail is set to ~3.30 V; important for WDT detector and RTC issues below.
- Isolated RS485 5 V: `AMS1117-5` from 12 V to `VDD_5V_S1`; note schematic allows external isolated 5 V via CN1 with Fuse2/Fuse6 removed. Verify isolation creepage/clearance and fuse selection.
- Rails 12 V / 5 V / 3.3 V each 3 A peak design; load estimate (MCU + TFT + Wi-Fi + CJM410 + AI module + relays) is within budget, but Wi-Fi/AI peak current should be measured.

## 5. Digital inputs X1-X12 (HW-REV-004/005)

- Topology per channel: `COM_IN -> R 3.3 K -> PS2805-4 LED pin 1`; `R 510 R` shunts LED input pins 1-2; field input connects to pin 2. Output: pin 15 to GND, pin 16 pulled up to 3.3 V via 10 K and via LED + 330 R; signal is active-low at MCU.
- With 24 V input and Vf ~1.2 V: opto LED current ≈ (24 - 1.2)/3300 - 1.2/510 ≈ 4.5 mA (good).
- At 12 V: ≈ 0.9 mA (marginal; likely not guaranteed to switch). **Designed for 24 V inputs; do not assume 12 V operation without changing resistor values / verifying.**
- All 12 inputs share one `COM_IN` (CN9); terminal blocks are 2-channel pairs: CN2 (X1/X2), CN16 (X3/X4), CN19 (X5/X6), CN22 (X7/X8), CN3 (X9/X10), CN15 (X11/X12).
- No per-channel TVS, fuse, RC filter or reverse-polarity protection; only opto isolation and series/shunt resistors. For EMC/industrial use, add TVS clamping, RC/ferrite filtering, and layout creepage/clearance review.
- `PS2805-4` AC-input opto supports either polarity, but verify CTR and turn-on threshold at temperature extremes.

## 6. Relay outputs Y1-Y8 (HW-REV-006/007/008)

- Drive chain: MCU `Y_n` -> LED of `PS2805-4` (series 330 R to GND) -> phototransistor emitter `OUTn` with 10 K pull-down -> `ULN2803ADWR` input -> relay coil between 12 V and ULN output.
- Fail-safe: on MCU reset/floating pin, output opto LED is off, 10 K holds ULN input low -> relay de-energised. This is good for safe state.
- Relays: `APAN3112` 12 V coil, 9.2 mA each (1309 Ω), 1N4148 flyback + LED 1.5 K indicator. Coil load total ~74 mA, ULN2803 easily drives it.
- Contact: 1 Form A (SPST-NO), 5 A 250 VAC / 5 A 30 VDC resistive; inductive rating lower (e.g. 2 A 250 VAC cosφ=0.4). **All 8 relays share `COM_OUT`**, each output is `OUT_RELAY_n` + `COM_OUT`; no NC contact.
- No per-output fuse, RC snubber/MOV on contacts, or output current sensing. For inductive/industrial loads add snubber/MOV and external fusing; COM_OUT trace/terminal must carry total current.
- PCB layout must keep 250 VAC contact side separated from low-voltage side and between COM_OUT/NO traces; verify creepage/clearance. Relay itself provides 5.29 mm clearance / 5.35 mm creepage contact-to-coil.
- ESD/EMC: no TVS on relay contacts; no ESD protection on USB-C ports; TFT backlight direct 3.3 V (no brightness control).

## 7. Reset and watchdog (HW-REV-009/010) - CRITICAL

- U12 `BD37B34FVM-CTR`: detection voltage 3.4 V (±2%), hysteresis 3.6% (~0.12 V), open-drain active-low reset; WDT active voltage range `VDET + VRHY` (~3.52 V) to 20 V.
- U12 VDD pin 4 is connected to `VDD_3.3V` (~3.30 V). **This is below the 3.4 V detection threshold; RO will hold RESET_MCU low and the MCU may never boot.**
- Timing: C44 on CTW = 100 nF -> tWH ≈ 2 × 100 nF × 1e6 = 0.2 s; C45 on CT = 100 nF -> tD ≈ 69 ms (matches schematic note). WDT reset pulse tWL ≈ 0.67 × CCTW × 1e6 ≈ 67 ms.
- INH/WDT_EN (pin 7) is pulled up by R78 10 K to 3.3 V -> **WDT enabled by default**. CLK has 10 K pull-down R79; MCU must drive P206/P205 (or disable WDT by driving P206 low before 0.2 s).
- RO tied to RESET_MCU with 10 K pull-up R73, 100 nF C40, reset button SW1, and CJM410 CHIP_PWD_L.
- Required fix/decision:
  - Replace U12 with `BD37B28FVM-CTR` (2.8 V) or `BD37B29FVM-CTR` (2.9 V) for 3.3 V rail, **or** power U12 from 5 V (then it monitors 5 V rail, less direct for MCU 3.3 V brownout).
  - Configure P206 (WDT_EN) and P205 (WDT_CLK) as GPIO outputs; decide whether to use external WDT as primary and/or enable internal RA6M5 WDT (`r_wdt` stack) as secondary.
  - Feed WDT_CLK with high pulses >= 0.5 us at period << 0.2 s (e.g. 20-50 ms), including during flash writes/LVGL flush/blocking operations; or hold WDT off during programming only if allowed by safety design.
  - Note: external WDT resets via RESET pin, so MCU reset-cause register may not indicate WDT reset; internal WDT gives explicit reset flag.

## 8. RTC (HW-REV-011)

- U13 `DS1307ZN+` datasheet recommended VCC = 4.5-5.5 V, but schematic ties VCC pin 8 to `VDD_3.3V` (and I2C pull-ups to 3.3 V). Operation at 3.3 V is out of specification (some parts may work on bench but not guaranteed over temperature).
- Recommend replacing with a 3.3 V RTC (e.g. PCF8563 / DS3231) or powering DS1307 from 5 V with appropriate I2C level shifting.
- Backup: CR2032 via D13 `1N4148` -> VBATT; Vf drop gives ~2.3 V at VBAT (within 2.0-3.5 V range but check low-battery margin). RTC I2C lines P400/P401 with 10 K pull-ups; verify FSP IIC0 pin config.

## 9. Storage / memory (HW-REV-012/013)

- Schematic has **no external EEPROM, QSPI or OSPI flash**; CJM410 is Wi-Fi only. Non-volatile storage available on-chip:
  - 8 KB Data Flash at `0x0800_0000` (100k P/E cycles).
  - 2 MB Code Flash (application currently ~365 KB; potential dual-bank/partition use but requires careful bootloader/linker design).
  - 512 KB SRAM.
- Current `r_app_storage_blob_t` is ~2.6 KB; A/B records (header + blob) ~5.3 KB -> fits internal 8 KB Data Flash with careful partition/alignment. Full 20 x 20 ladder programs + Web assets + OTA staging will NOT fit in 8 KB; add external QSPI/OSPI flash or use code-flash partitions/bootloader.
- FSP `r_flash_hp` (and Flash HP driver stack) still missing from project; add via FSP Configurator/stack generation to access Data Flash. No external OSPI driver needed for current hardware unless an external flash is added.

## 10. Communication / HMI / other (HW-REV-014..020)

- RS485: `ISO1500DBQR` isolated transceiver with isolated 5 V, `SM712` TVS, 120 R fixed termination; good for PC-LINK/Modbus. Confirm DE/RE control and whether 120 R should be jumper-selectable for multi-drop.
- Wi-Fi: CJM410 UART on P505/P506 plus USB (ART firmware update). Mode pins JP3/JP4: note "GPIO4 high = UART mode, low = ART mode", GPIO_IOE1 high if unused; verify straps default for normal UART.
- AI module: UART on P613/P614 (labels `AI_MODULE_TXD2/RXD2` but pins are TXD7/RXD7); 3.3 V supply on CN8. No I2C; verify module supply current.
- USB: 3 x USB-C; no ESD protection arrays shown; verify USB-C CC termination resistors (for C-to-C cables) and VBUS fuses.
- TFT/touch: display SPI_C 4-wire on P406/P700-P704; touch bit-bang on SPI_B P109-P112 + IRQ P301; 7 buttons on P113/P114/P115/P609-P611/P800; backlight always on (no PWM).
- RTC battery, 24 MHz + 32.768 kHz crystals present; SWD debug connector JP1 present.
- No analog input/output front-end; GENIE analog compare `G1-G4` needs external ADC conditioning.
- No dedicated safety/E-stop input or safety relay; PLC safety functions cannot be safety-rated through firmware alone.

## 11. Prioritized action list before Phase 1 bring-up

1. **HW-REV-009**: fix/replace `BD37B34FVM-CTR` (use 2.8 V/2.9 V variant for 3.3 V rail) and verify 3.3 V rail; otherwise board may not boot.
2. **HW-REV-011**: fix DS1307 supply (use 3.3 V RTC or 5 V + level shift).
3. **HW-REV-001/010**: rewrite FSP pin config for custom board; fix X1/X3 mapping; add P205/P206 WDT config and early feed/disable strategy.
4. **HW-REV-002/003**: review 24 V input buck margin, add reverse-polarity and surge protection.
5. **HW-REV-004/005**: verify 24 V input threshold/temperature, add input TVS/RC if industrial EMC required.
6. **HW-REV-006/007**: verify relay/load ratings, add contact snubbers/MOV/fuses, review high-voltage layout.
7. **HW-REV-012**: add FSP `r_flash_hp` stack and use 8 KB Data Flash for A/B config; decide external QSPI for large programs/Web assets.
8. **HW-REV-015/016**: add USB ESD protection, verify USB-C CC resistors and Wi-Fi mode straps.
9. If PLC needs analog/safety: add analog front-end and hardware safety relay/E-stop circuit in next hardware revision.

## 12. Answers to "can this hardware be a PLC?"

- **Logical PLC controller**: yes - 12 opto-isolated 24 V digital inputs, 8 relay outputs, RTC, isolated RS485, Wi-Fi, TFT/touch/buttons, 512 KB RAM and 2 MB code flash are enough for ladder/function-block PLC, timers/counters, schedules, HMI, Web/API and storage (compact config).
- **Industrial PLC product**: not yet - must fix reset/WDT/RTC issues, improve input/output protection and 24 V surge margin, add hardware safety/E-stop, analog front-end if required, external QSPI if large storage/OTA needed, and pass EMC/thermal/electrical safety validation.

## 13. Firmware closure status after batch 2 code changes (2026-12-22)

Implemented on the firmware side (build verified, board test pending):
- **HW-REV-001 / D2-HW-003**: Generated pin data (ra_gen/pin_data.c), sp_pin_cfg.h, hal_data.c, ector_data.c/h updated for Smart Relay v2:
  - X1..X12 = P511, P512, P513, P805, P003-P006, P102-P105 as GPIO inputs with pull-up; r_iopin.h X1/X3 swap fixed.
  - Y1..Y8 = P203/P202/P313/P314/P908-P905 outputs (unchanged, matches schematic).
  - WDT_EN=P206, WDT_CLK=P205 output low (WDT disabled at boot); RTC IIC0 on P400/P401; old EK OSPI/Arduino/IIC1/SCI4 pin conflicts removed from generated pin data.
  - Note: configuration.xml pin tab still contains the legacy RA6M5 EK definition and MUST be synchronized in FSP Configurator before regenerating (generated files are authoritative for the current build).
- **HW-REV-009/010 / D2-HW-004**: r_wdt_ext.c/.h drives external WDT: disabled during boot/all demos, enabled at end of R_APP_Runtime_Init, 50 ms periodic kick from runtime loop, SysTick 1 ms tick, forced kicks between Data Flash erase/write chunks, disabled in pre-reset callback. Works with replacement BD37B28/BD37B29 (or fixed 3.3 V-compatible supervisor); BD37B34 hardware must still be replaced/verified.
- **HW-REV-011**: Firmware RTC transport switched from IIC1 (P511/P512) to IIC0 (P400/P401) matching schematic. Hardware DS1307 3.3 V supply issue remains a board rework item (use 3.3 V RTC or 5 V + level shift).
- **HW-REV-012 / D2-HW-008**: FSP r_flash_hp 6.5.0 stack added; r_storage_flash + r_app_storage now use internal 8 KB Data Flash A/B slots at  x08000000 and  x08001000; boot restore, atomic commit, readback validation, factory clear implemented.
- **HW-REV-013**: Storage blob ~2.5 KB, A/B record 2.5 KB each fits 8 KB Data Flash; full ladder/Web/OTA assets still need external QSPI or code-flash partition.

Still hardware/schematic actions (cannot be completed in firmware):
- Replace/verify U12 BD37B34 (3.4 V) -> BD37B28 (2.8 V) or BD37B29 (2.9 V) on 3.3 V rail; verify rail ~3.30 V.
- Fix DS1307 supply (3.3 V RTC or 5 V + I2C level shift).
- Review 24 V input buck margin (FR9863FS9 28 V recommended / 30 V abs vs SMBJ30A clamp ~48 V) and add reverse-polarity protection.
- Add input TVS/RC, output relay snubber/MOV/fusing, USB ESD arrays; verify USB-C CC resistors and CJM410 mode straps.
- Optional: analog front-end for G compare, hardware safety/E-stop relay, external QSPI for large storage/OTA.
- Run board bring-up/test matrix (LCDTEST, touch 4 corners, PLL160/SPI20, relay/input/WDT/reset/power-cycle, flash save/restore/power-cut). No hardware test has been performed in this session.
