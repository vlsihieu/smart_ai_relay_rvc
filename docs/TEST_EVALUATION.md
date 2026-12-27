# Test & Evaluation Report — Smart AI Relay firmware

Baseline: branch `spi_ek_ra6m5_ep` @ `8ed7e15` (2026-12-27). Method: full-source static review,
scripted audits, and from-scratch builds. **No board was attached during this evaluation**
(no J-Link present on the host), so §4 remains to be executed on hardware.

## 1. Build evaluation (from scratch)

`make clean && make -j8 all` in `e2studio/Debug`, for both gates:

| Config | Result | text/data/bss | Warnings total | Warnings in hand-written code |
|---|---|---|---|---|
| `APP_DEMO_APP` | EXIT=0 | 527796 / 5092 / 258228 | 5556 | **0** |
| `APP_DEMO_LCDTEST` | EXIT=0 | 14756 / 0 / 7296 | 5556 | **0** |

Warning classification (fresh APP build): 5041 in LVGL vendor headers (`src/third_party`),
515 in EEZ-generated UI code, **0 in hand-written code**. Note: incremental builds report
"0 warnings" because vendor objects are cached — the correct gate is therefore
**"0 warnings in hand-written code on a clean build"**, which passes.

Memory budget (APP): flash 532888 B of 2 MB (~25%), RAM 263320 B of 512 KB (~50%),
Data Flash map fits the 8 KB device (see `docs/IMPLICIT_CONTRACTS.md` §6).
Rebuilds are size-deterministic (identical `text/data/bss` across clean builds).

## 2. Static audits (all passing)

- **Source sweep** (155 files, ~98k lines incl. generated): 0 TODO/FIXME, 0 `malloc`,
  0 unsafe string functions, infinite loops only in demos/diagnostic drains with exits,
  software-reset sites only the intentional restart/factory paths.
- **Comments:** 129 hand-written files audited — all have house `@file/@brief` headers and every
  public function carries `@brief` (0 gaps; standard in `docs/COMMENT_STYLE.md`).
- **Pins:** `configuration.xml` vs `ra_gen/pin_data.c` — 78 pins both sides, functions match;
  deltas P1100/P1101 (USB-HS, unused) and P212/P213 (XTAL, expected) in
  `docs/hardware/CONFIGURATION_SYNC.md`.
- **i18n:** dictionary 423 entries, 0 duplicate keys; every Traditional Chinese character in the
  dictionary/patterns verified present in the generated TC subset fonts (393 codepoints).

## 3. Functional status by area (code level)

Complete in code and reviewed: runtime loop + dual watchdogs (incl. hook-serviced blocking waits),
UI navigation + touch/key input, EN/繁體中文 switching with persistence, PLC engine
(rules/schedules/timers/counters/retentive), A/B Data Flash storage, GENIE over RS485+USB,
CJM410 Wi-Fi integration (SoftAP/WPS/transparent poll), HuskyLens (probe/query/Learn/Forget),
LCD SPI fault recovery with backoff. Known code-level limits are tracked in
`docs/ui/23-ui-gaps-checklist.md` and `docs/IMPLICIT_CONTRACTS.md`.

## 4. Board test plan (execute on hardware, then tick)

Each group passes only with evidence noted (log snippet / photo / measurement):

1. **Power & reset:** 3.3 V rail ≈ 3.30 V; U12 type verified (BD37B28/29 or rail measured compatible);
   `RESET_MCU` high after power-up; 10× power cycles boot to HOME without hangs.
2. **LCD/touch:** panel init, 4-corner touch calibration flow, raw/pixel readouts sane;
   navigate every screen by touch and by keys; induce an SPI fault (or debug flag) and confirm
   the panel recovers via `R_ILI9341_Recover()` backoff without reboot.
3. **Relay/inputs:** each Y output actuates its relay; pulse durations within ±10%; X1–X12 masks
   follow inputs; safe state on reset/power-loss puts all relays OFF.
4. **RTC:** CR2032 fitted; VCC measured at the chip; I2C ACK at 0x68; set Date & Time in Settings,
   time persists across power cycle; weekly schedule fires within the target minute.
5. **Storage:** Save Program/Settings → reboot restores exactly; 5× power-cut mid-save always
   boots with the previous valid slot; factory reset returns defaults; touch calibration survives.
6. **AI:** HuskyLens connected: query loop updates last-result/count; Learn a new object ID,
   Forget clears it; disconnect cable → AI offline + AI programs stopped; reconnect restores.
7. **Wi-Fi/Web:** Settings → Start SoftAP; phone joins `RA6M5-RELAY`, TCP `PING`→`PONG`, browser
   `GET /` returns the firmware-served status page and `/relay?ch=N&on=M` toggles the relay;
   QR screen shows the real IP/page; WPS station join; Disconnect returns to NOT CONFIGURED.
8. **GENIE:** PC-LINK frames over RS485 and USB return valid responses; corrupt frame is dropped.
9. **Soak:** 8 h powered run with UI navigation and relay cycling; no reset (log `[APP] Reset reason`
   must never repeat `WDT`/`IWDT`), no watchdog trips in RTT.

## 5. Production gate

Release requires: all §4 groups passing with evidence; RTC/U12 hardware items closed (§4.1/§4.4);
per-device Wi-Fi credentials (today's AP defaults are compile-time constants in source);
a tagged release commit rebuilt from a clean checkout (e2studio project refresh for the
deleted/added files) under both gates in §1; and an explicit decision on the Wi-Fi/Web scope
(§3 of `23-ui-gaps-checklist.md`).

**Verdict:** the source is complete enough to enter board evaluation — defects found by the static
phase are fixed and both build gates are clean for hand-written code. Production readiness is
blocked solely on §4 hardware verification and the §5 items, not on missing code.
