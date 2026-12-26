# Module 08 — CJM410 WiFi module (AT-command engine)

| Field | Value |
|---|---|
| Module ID | `MOD-WIFI` |
| Source | `src/drivers/cjm410/r_cjm410.c`, `r_cjm410.h` (portable driver); adapter: `src/services/communication/wifi/` |
| Hardware | CJM410 WiFi module (AT firmware v2.6) on SCI6 HSUART |
| FSP dependency | None inside the driver — all I/O through `cjm410_transport_t` injected by the service adapter |
| Traceability | BUG-016…024, BUG-030, CFG-002/003; OPEN-014; TEST-HW-007 |

## 1. Purpose and architecture

The driver is a **portable, blocking AT-command engine**: it never calls FSP directly.
The service adapter (`r_cjm410_service.c`) owns the SCI6 instance and injects four transport callbacks:

```c
transport.write     = r_cjm410_svc_transport_write;   // SCI write, poll TX_COMPLETE with idle hook
transport.read      = r_cjm410_svc_transport_read;    // drain the ISR-fed RX ring
transport.delay_ms  = r_cjm410_svc_transport_delay_ms;
transport.reset     = r_cjm410_svc_transport_reset;   // only if R_CJM410_SVC_USE_HW_RESET == 1 (default 0)
transport.set_baud  = NULL;                            // never assigned (see BUG-020 guard)
```

The FSP callback `wifi_cjm410_uart_callback` (service) arms a 1-byte RX read, pushes completed bytes into a
1024-byte ring, and counts UART errors. The driver itself implements command framing, terminal-response
classification (`OK`/`+OK`/`+err`), transparent-mode escape, probing, and the WiFi/socket/MQTT/HTTP command families.

## 2. FSP configuration (`g_uart_cjm410`, from `ra_gen/hal_data.c`)

| Item | Value |
|---|---|
| Peripheral / channel | SCI6 (`channel = 6`) |
| Format | 115200 baud (0.394% error: `cks=0, brr=4, mddr=235, bgdm=1, brme=1`), 8N1 |
| Interrupts | RXI/TXI/TEI/ERI at IPL 12 |
| RX FIFO trigger | 14 (FSP still delivers per-byte callbacks; ≤15 bit-times latency) |
| DTC | None |
| Callback | `wifi_cjm410_uart_callback` — **CFG-002 fix:** the generated config previously named a non-existent `cjm410_ra6m5_uart_callback` |

## 3. Pin configuration

| Signal | Pin | Mode | Notes |
|---|---|---|---|
| RXD6 | P505 (`WIFI_RX_Pin`) | Peripheral SCI, drive HIGH | **CFG-003 fix:** was not muxed at all |
| TXD6 | P506 (`WIFI_TX_Pin`) | Peripheral SCI, drive HIGH | Board header JP6.4 (RXD) / JP6.6 (TXD) per service config comment |
| CHIP_PWD_L (HW reset) | — | Not configured | `R_CJM410_SVC_USE_HW_RESET = 0` default; enabling it needs a real pin definition (OPEN-014) |

## 4. Configuration parameters

Driver (`r_cjm410.h` / defaults in `cjm410_config_default`):

| Macro / field | Value | Meaning |
|---|---|---|
| `CJM410_HSUART_BAUDRATE` | 115200 | Fixed HSUART rate for this integration |
| `CJM410_ENABLE_DYNAMIC_BAUD_PROBE` | 0 | Dynamic baud probing disabled — MCU and module must both be 115200 |
| `CJM410_PROBE_RETRY_COUNT / _DELAY_MS` | 3 / 250 ms | `AT+VER=` probe retries |
| `boot_wait_ms` (default config) | 5000 ms | Boot wait: after HW reset, or — since BUG-017 — also when no reset callback exists |
| `command_timeout_ms`, `response_idle_ms`, `command_mode_guard_ms` | config defaults | Per-command total/idle timeouts and `+++` guard time |

Service (`r_cjm410_service_cfg.h`): RX ring 1024 B, line buffer 600 B, TX timeout 250 ms, poll 5 ms;
default SoftAP provisioning SSID `CJN-WiFi`, channel 6, max stations 5, TCP port 5000
(application-layer defaults in `r_app_wifi`).

## 5. Software interface (grouped)

Core engine: `cjm410_init/deinit`, `cjm410_hardware_reset`, `cjm410_auto_probe`, `cjm410_execute`,
`cjm410_process`, `cjm410_last_at_error_get`, `cjm410_enter_command_mode`, `cjm410_enter_transparent_mode`,
`cjm410_transparent_write/read`.

WiFi/network: `cjm410_get_version/link_status/mac`, `cjm410_scan`, `cjm410_connect_open/station`, 
`cjm410_start_soft_ap_open/configure_soft_ap`, `cjm410_disconnect`, TCP/UDP client/server setters,
`cjm410_ping`, `cjm410_get/set_ip_config`, `cjm410_set_dhcp_client`, `cjm410_set_dns_servers`.

Protocols: MQTT configure/publish/subscribe, HTTP client set, SNTP enable/zone/time,
`cjm410_get_hsuart_config/set_hsuart_config`, `cjm410_set_debug_output`, `cjm410_save/apply/reset`,
`cjm410_restore_factory_defaults`, `cjm410_get_rssi` (returns UNSUPPORTED — AT v2.6 has no RSSI command).

## 6. Operation

1. **Service init:** open SCI6 → arm 1-byte RX → build transport → `cjm410_init` (memset driver, assumes
   transparent mode after boot, hardware-resets if a reset callback exists, otherwise waits `boot_wait_ms`).
2. **Command execution (`cjm410_execute`):** drain pending bytes (bounded since BUG-019), format `CMD\r\n`,
   write, then consume RX chunks under a total timeout + idle timeout while capturing the response
   (bounds-checked) and feeding the line parser. Terminal lines end the command; capture overflow now
   outranks AT errors (BUG-023) and partial lines are discarded on timeout exits.
3. **Entering command mode:** guard-time silence + `+++` + guard time, then **verified** by an actual
   `AT+VER=` probe; auto-probe re-escapes before every retry (BUG-016) instead of assuming the first escape worked.
4. **Transparent mode:** entering via `ATO=`; reads honour a true total timeout even under a continuous
   trickle of bytes (BUG-018).

## 7. Error handling

- `+err=-1..-4` map to `INVALID_COMMAND / INVALID_PARAMETERS / FORBIDDEN_OPERATION / SYSTEM_OPERATION`
  (`cjm410_last_at_error_get`); unknown codes map to `AT_ERROR_UNKNOWN`.
- Line parser caps input at 511 chars with an overflow flag instead of overflowing the buffer;
  the `+err` number parser saturates instead of overflowing `int` (BUG-022).
- `set_hsuart_config`: changing the module baud without a transport `set_baud` hook is now refused
  with `UNSUPPORTED` instead of silently desynchronising the link (BUG-020).
- `http_connect`: `request_timeout_ms + 1000` is overflow-validated (BUG-024).

## 8. Design idea (for reviewers)

AT-command state engine over UART: commands are issued as a scripted sequence (probe `AT`, set mode,
join/start AP, open TCP server) with per-step token waits (`OK`/`ERROR`/connect markers) and bounded
timeouts, so a dead module degrades to a fault state instead of hanging boot. After setup the module
enters transparent data mode and the service forwards lines both ways. The application controller
(`r_app_wifi`) mirrors the other transports (lifecycle + health state) but is **not yet polled by the
runtime** — wiring it into the snapshot (wifi_state/IP/RSSI) is Batch 3 (D3-WIFI-001).

## 9. Known issues

- **OPEN-014:** HW-reset path cannot compile today (`WIFI_RESET_Pin` undefined); boot-wait (BUG-017) is the mitigation.
- Flow-control `RTS` is configured with no pin — harmless (CTSE=0) for the expected 2-wire JP6 hookup (CFG-007 note).
- Bench checks: **TEST-HW-007** (probe, SoftAP/Station, transparent data).
