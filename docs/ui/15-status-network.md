# UI 15 — Status: Network

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_STATUS_NETWORK` (12), EEZ, objects `status_network_*` |
| Refresh | `ui_refresh_status_network()` |
| Entry | Status System (hint/SELECT); Home shortcut v3; Settings row 3 |

## Purpose
Connectivity at a glance: Wi-Fi state + signal, IP address, Web App reachability, UART/USB presence.

## Data shown
- Badge = Wi-Fi state (`CONNECTED`/`CONNECTING...`/`DISCONNECTED`/`NOT CONFIGURED`).
- `v0` `CONNECTED (-58 dBm)`-style or the bare state; `v1` IP or `--`;
  `v2` Web App `ONLINE` (green) / `OFFLINE` (gray); `v3` `UART OK|...|ERR|-- • USB ON|OFF`.

## Actions
Display page (no cursor): hint `Diag →` / SELECT → Status Diagnostics; BACK → Status System.

## Code map
Refresh `ui_refresh_status_network()`; values from snapshot `wifi_state/wifi_rssi_dbm/ip/webapp_online`.

## Verification / honesty
Code complete, but the runtime does not poll the Wi-Fi service yet (Batch 3, D3-WIFI-001), so this
screen legitimately reads `NOT CONFIGURED` today. Values will go live when the runtime wires
`R_APP_Wifi_*` into the snapshot — no UI change needed then.
