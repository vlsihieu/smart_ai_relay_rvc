# smart_ai_relay_rvc

Smart AI Relay firmware (RA6M5) plus a GX-Works2-style web ladder editor.

## Web ladder editor

See [`web/README.md`](web/README.md): run `python -m http.server 8000` inside
`web/`, open http://localhost:8000, and either use the built-in virtual board
simulator or connect the real board over USB serial (WebSerial, Chrome/Edge)
to download/upload GENIE PC-LINK ladder pages (LW/LR) and monitor coils.