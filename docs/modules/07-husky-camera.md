# Module 07 — HuskyLens AI camera (SEN0305 protocol)

| Field | Value |
|---|---|
| Module ID | `MOD-HUSKY` |
| Source | `src/drivers/camera/r_husky.c`, `r_husky.h`; service: `src/services/camera/` |
| Hardware | DFRobot HuskyLens (SEN0305) over UART |
| FSP dependency | SCI UART instance `g_uart_husky` (SCI7), accessed through the instance function-pointer table |
| Traceability | BUG-011/012/013; OPEN-008; TEST-HW-006 |

## 1. Purpose

Implements the HuskyLens host protocol (SEN0305) on the RA6M5 side: framed request/response commands for
connection knock, algorithm selection, learning/forgetting, photo/screenshot, result queries
(blocks/arrows by id), custom names, model save/load and Pro-model detection — with an interrupt-fed RX ring
and per-byte timeouts.

## 2. FSP configuration (`g_uart_husky`, from `ra_gen/hal_data.c`)

| Item | Value |
|---|---|
| Peripheral / channel | SCI7 (`channel = 7`) |
| Format | **9600 baud** (0.001% error), 8N1 — the SEN0305 serial default |
| Interrupts | RXI/TXI/TEI/ERI at IPL 12 |
| DTC/FIFO | None |
| Callback in Configurator | `NULL` — the driver registers its own callback immediately after Open (by design, not an omission) |

## 3. Pin configuration

| Signal | Pin | Mode |
|---|---|---|
| TXD7 | P613 (`AI_MODULE_TXD2_Pin`) | Peripheral SCI (group SCI1_3_5_7_9) |
| RXD7 | P614 (`AI_MODULE_RXD2_Pin`) | Peripheral SCI |

## 4. Protocol constants (`r_husky.h`)

| Macro | Value | Meaning |
|---|---|---|
| `R_HUSKY_PROTOCOL_ADDRESS` | `0x11` | SEN0305 device address byte in every frame |
| `R_HUSKY_MAX_PAYLOAD_SIZE` | 128 B | Hard cap; oversized frames are rejected |
| `R_HUSKY_UART_RX_RING_SIZE` | 256 B | ISR-fed RX ring |
| `R_HUSKY_DEFAULT_TIMEOUT_MS` | 1000 ms | Default per-byte/per-command timeout (driver standalone) |
| `R_HUSKY_SVC_TIMEOUT_MS` | 200 ms | Service timeout used by the runtime (fast unplug detection, bounded auto-reconnect probe) |
| `R_HUSKY_SVC_CONTROL_TIMEOUT_MS` | 1000 ms | Service timeout for model-reloading control commands (SetAlgorithm, Learn, Forget, Save/Load model) |
| `R_HUSKY_SVC_DEFAULT_ALGORITHM` | `R_HUSKY_ALGO_OBJECT_RECOGNITION` | Default AI algorithm selected during service init |
| `R_HUSKY_KNOCK_RETRY_COUNT` | 5 | Connection-knock retries in `Ping` |

Frame format: `0x55 0xAA 0x11 LEN CMD DATA… CHECKSUM` (8-bit sum of all preceding bytes).
Corrected command codes (BUG-011, against the official SEN0305 protocol v0.5.1):

| Command | Code | Notes |
|---|---|---|
| RETURN_INFO / BLOCK / ARROW | 0x29 / 0x2A / 0x2B | 10-byte little-endian payloads |
| REQUEST_KNOCK / ALGORITHM | 0x2C / 0x2D | |
| RETURN_OK | 0x2E | |
| REQUEST_CUSTOM_NAME / PHOTO | 0x2F / 0x30 | |
| REQUEST_SEND_KNOWLEDGES (save model) | **0x32** | Payload: file number u16 LE |
| REQUEST_RECEIVE_KNOWLEDGES (load model) | **0x33** | Payload: file number u16 LE |
| REQUEST_LEARN / FORGET | 0x36 / 0x37 | |
| REQUEST_SAVE_SCREENSHOT | 0x39 | |
| REQUEST_IS_PRO / RETURN_IS_PRO | **0x3B** | Same code both ways; payload u16 (1 = Pro) |
| RETURN_BUSY / RETURN_NEED_PRO | **0x3D / 0x3E** | Error returns (previously swapped) |

## 5. Software interface

Driver (`r_husky_t` instance owned by the caller/service):

```c
fsp_err_t R_HUSKY_Init(r_husky_t * p_driver, uart_instance_t const * p_uart, uint32_t timeout_ms);
fsp_err_t R_HUSKY_Close(r_husky_t * p_driver);
// command helpers: Ping, SetAlgorithm, GetResults/ById, Learn, Forget,
// SavePhoto, SaveScreenshot, SaveModel(file_number), LoadModel(file_number),
// SetCustomName, IsPro, GetInfo, GetResultCount/GetResult …

```

Service layer (used by the integrator, snapshot-based):

```c
r_husky_status_t R_HUSKY_SVC_Init(void);        // open + ping + default algorithm (best-effort probe)
bool             R_HUSKY_SVC_IsReady(void);
r_husky_status_t R_HUSKY_SVC_Update(r_husky_svc_query_mode_t mode, r_husky_svc_snapshot_t * p_snapshot);
r_husky_status_t R_HUSKY_SVC_SetAlgorithm(r_husky_algorithm_t algorithm);
r_husky_status_t R_HUSKY_SVC_Learn(uint16_t id);
r_husky_status_t R_HUSKY_SVC_SaveModel(uint16_t file_number);
r_husky_status_t R_HUSKY_SVC_LoadModel(uint16_t file_number);
r_husky_status_t R_HUSKY_SVC_IsPro(bool * p_is_pro);
```

## 6. Operation

1. **Init:** validate instance + API pointers (incl. `communicationAbort` since BUG-012) → `open()` →
   `callbackSet(r_husky_uart_callback, driver)` → ready. Bytes arriving in the open→callbackSet window are
   consumed by the FSP ISR and discarded — harmless because the camera has not been commanded yet.
2. **TX:** frame built on the stack, written via instance `write()`, caller blocks until TX_COMPLETE
   (the stack frame stays alive for the whole wait). On timeout/error the driver now aborts TX (BUG-012)
   so the following command is not rejected with `FSP_ERR_IN_USE`.
3. **RX:** ISR pushes bytes into the ring (all ISR-shared state is `volatile`); the parser polls bytes out
   with per-byte timeouts, verifies header/address/length/checksum, and decodes INFO/BLOCK/ARROW payloads.
4. **Service init behaviour:** ping failures are best-effort — `IsPro` probe failure is swallowed into
   “not pro” by the service instead of failing the whole init.
5. **Runtime algorithm selection:** `R_HUSKY_SVC_Init()` applies the default algorithm; the runtime
   (`r_app_runtime.c`) then switches to `ai.algorithm` if configured differently, and later model
   changes on AI Detail call `R_HUSKY_SVC_SetAlgorithm()` through `R_APP_CMD_AI_SET_ALGORITHM`
   (values 0..6 matching `r_husky_algorithm_t`; rollback on failure; session only).

## 7. Error handling

- Oversized payloads (>128 B) and result counts >32 are rejected before any buffer write.
- Checksum mismatch / wrong address → protocol error for that transaction; ring state is resynchronised by the parser.
- Custom-name payload format `[id, len+1, chars…, 0x00]` matches the SEN0305 reference examples.

## 8. Design idea (for reviewers)

Packet protocol over UART (0x55 0xAA header, command, length, data, checksum): the service sends a
query and assembles the response frame with per-byte timeouts. The runtime owns the cadence (boot
probe at 600 ms, `QUERY_ALL` every 200 ms while connected, silent re-probe every 2 s while offline
so hot-plug connect/disconnect updates the UI without reset) and folds BLOCK results into the snapshot
(`detect_count`, `detect_id_count[256]`, `last_result`) — the driver/service know nothing about
rules; all interpretation lives in the engine (module 11). Failure handling is streak-based
(3 failed queries → OFFLINE/E201), and "Test Recognition" is query-only by construction.

## 9. Known issues

- **OPEN-008:** timeouts are per-byte, so a disconnected camera can block a logical command far longer than
  the nominal 1000 ms (e.g. knock retries). A total-deadline redesign is documented but not yet implemented;
  the runtime service bounds each transaction to 200 ms (`R_HUSKY_SVC_TIMEOUT_MS`) and control commands use
  1000 ms (`R_HUSKY_SVC_CONTROL_TIMEOUT_MS`).
- **Real-board notes (27/12/2026):** schematic crystal is 24 MHz (`X322524MOB4SI-24MHz`), so clock config
  must be XTAL 24 MHz / PLL1 ?3 ?20 = 160 MHz / PLL2 ?3 ?30 = 240 MHz; the old 20 MHz assumption made UART
  20% fast and caused `[APP] HuskyLens init failed: status=3 fsp=0x14`. After the clock fix + UART wiring
  (CN8 pin2 RXD7 ? camera T, pin3 TXD7 ? camera R, UART 9600 8N1), RTT logs `[APP] HuskyLens connected`.
  Runtime now auto-detects unplug (~1 s, 3 failed 200 ms polls ? OFFLINE/E201) and auto-reconnects while
  offline (silent probe every 2 s ? CONNECTED, E201 cleared) without a board reset. Default algorithm is
  Object Recognition (2) for medicine-bottle recognition with AI Relay Rules.
- Bench checks: **TEST-HW-006** (knock, algorithm switch, learn, save/load model to SD).
