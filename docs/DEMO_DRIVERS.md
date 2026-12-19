# Demo từng driver RA6M5 (mỗi lần build 1 driver)

Cơ chế: **một macro duy nhất** `APP_DEMO_SELECT` trong
`spi_ek_ra6m5_ep\e2studio\src\applications\inc\r_app_config.h` chọn đúng một demo driver.
`hal_entry()` gọi `R_APP_Main()`; `R_APP_Main()` chỉ gọi `R_DEMO_*_Run()` tương ứng.
Các demo còn lại vẫn được biên dịch nhưng không được gọi, và linker bỏ phần không dùng
(`-ffunction-sections`/`--gc-sections`).

## Cách chọn demo

### Cách 1: sửa 1 dòng trong `r_app_config.h`

```c
/* >>> EDIT THIS ONE LINE TO PICK THE DRIVER DEMO <<< */
#define APP_DEMO_SELECT      APP_DEMO_RELAY
```

Giá trị hợp lệ:

| Macro | # | Demo | File | Driver / service |
|---|---|---|---|---|
| `APP_DEMO_BUTTON` | 1 | 7 nút nhấn | `r_demo_button.c` (dùng lại `r_app_btn.c`) | `R_BTN` / `R_BTN_SVC` |
| `APP_DEMO_RELAY` | 2 | 8 relay Y1..Y8 | `r_demo_relay.c` | `R_RELAY` / `R_RELAY_SVC` |
| `APP_DEMO_IOPIN` | 3 | 12 ngõ vào quang | `r_demo_iopin.c` | `R_IOPIN` / `R_IOPIN_SVC` |
| `APP_DEMO_DISPLAY` | 4 | LCD 3.5" ILI9488 480×320 + GFX + cảm ứng | `r_demo_display.c` | `R_ILI9341` (ILI9488), `R_GFX`, `R_TOUCH` / `R_DISPLAY_SVC` |
| `APP_DEMO_RTC` | 5 | DS1307 I2C + NVRAM | `r_demo_rtc.c` | `R_RTC` / `R_RTC_SVC` |
| `APP_DEMO_RS485` | 6 | RS485 nửa song công | `r_demo_rs485.c` | `R_RS485` / `R_RS485_SVC` |
| `APP_DEMO_CAMERA` | 7 | HuskyLens AI camera | `r_demo_camera.c` | `R_HUSKY` / `R_HUSKY_SVC` |
| `APP_DEMO_WIFI` | 8 | CJM410 SoftAP + TCP | `r_demo_wifi.c` | `R_CJM410` / `R_CJM410_SVC` |
| `APP_DEMO_USB` | 9 | USB CDC-ACM | `r_demo_usb.c` | `R_USB_CDC_*` (driver trực tiếp) |
| `APP_DEMO_UI` | 10 | LVGL 8.3 + EEZ UI (480×320, boot `HOME`) | `r_demo_ui.c` | `lvgl_port` + `R_DISPLAY_SVC` |

Sau khi sửa macro: build bằng task VS Code **Build RA6M5 (make all)**, hoặc trong `Debug`:

```powershell
make all -j8
```

### Cách 2: dùng script (đổi macro + build + tùy chọn flash)

```powershell
cd D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio
.\scripts\demo.ps1 list
.\scripts\demo.ps1 relay                 # đổi macro, build ra Debug\spi_ek_ra6m5_ep.hex
.\scripts\demo.ps1 relay -Flash          # build + nạp J-Link + reset
.\scripts\demo.ps1 display -Clean        # make clean rồi build lại
.\scripts\demo.ps1 usb -NoBuild          # chỉ đổi macro
```

(Trong PowerShell nếu bị chặn execution policy: `powershell -ExecutionPolicy Bypass -File .\scripts\demo.ps1 relay`.)

## Xem log

Tất cả demo in log qua **SEGGER RTT kênh 0** (`APP_PRINT`). Mở **J-Link RTT Viewer**, chọn device
`R7FA6M5BH`, giao diện SWD 4 MHz (hoặc attach vào target đang chạy), kênh 0. Nếu không thấy log,
kiểm tra RTT control block `_SEGGER_RTT` trong `Debug\spi_ek_ra6m5_ep.map` và cấu hình địa chỉ trong RTT Viewer.

## Kỳ vọng từng demo

| Demo | Phần cứng cần | Hiện tượng / log RTT |
|---|---|---|
| `button` | Board RA6M5 | Bấm/nhả S1..S7: log `ON`, `OFF`, `CLICKED`, giữ > 1 s `LONG_PRESSED`, giữ lâu `REPEAT` |
| `relay` | Board + tải/đèn ở Y1..Y8 (nếu muốn) | Relay Y1..Y8 lần lượt ON 400 ms / OFF 150 ms; ALL ON; ALL OFF; Y1 pulse 300 ms; log `active=0x..` |
| `iopin` | Cấu hình chân X1..X12 trong FSP (OPEN-001) | Mặc định **dừng và cảnh báo** vì FSP chưa có `X1_Pin..X12_Pin`; sau khi gán chân trong FSP: log `changed/rising/falling/active`, `pulse_count` mỗi 1 s. Đặt `R_DEMO_IOPIN_FORCE_FALLBACK` = 1 để đọc chân fallback (chỉ thử trên bàn, có xung đột IIC1/OSPI0/LED1) |
| `display` | Module 3.5" ILI9488 480×320 cắm SPI0 (P700..P702, CS P406, DC P703, RST P704) + XPT2046 | Màn hình hiện tiêu đề, 3 ô RGB, hình tròn/vuông, nút `TOUCH ME` trên toàn bộ khung 480×320. Chạm: log `PRESSED x=.. y=..`, chạm nút đổi màu + `Button hit #n`, nhả: `RELEASED`. Cảm ứng cần hiệu chuẩn lại trên bàn (OPEN-009, xem `r_touch.h`) |
| `rtc` | DS1307 trên IIC1 (P511 SDA, P512 SCL) + pin CR2032 | Log `Init OK`, giờ ISO-8601 mỗi giây + `unix`, bộ đếm boot trong NVRAM tăng mỗi lần reset. Nếu pin mất/chip dừng: tự ghi giờ mặc định trong `r_app_config.h` |
| `rs485` | USB-RS485 nối A-A, B-B, GND-GND (DE P311) | Mỗi 3 s log `TX ... PING RA6M5 RS485`; gửi dòng `PING` (có hoặc không có CR/LF) từ PC → log `RX len=...` + `TX ... PONG RA6M5 RS485` |
| `camera` | HuskyLens SCI7 (TXD7 P613, RXD7 P614, 9600 8N1) | Log `Probing...` rồi `HuskyLens ready`; đưa vật/face vào camera → log `count`, từng `BLOCK`/`ARROW`; không có camera thì báo lỗi và thử lại mỗi 5 s |
| `wifi` | CJM410 SCI6 (TXD6 P506, RXD6 P505, 115200) | Chờ boot + probe `AT+VER=`, tạo SoftAP `RA6M5-DEMO` / `1234567890`, TCP server `192.168.4.1:5000`, vào `ATO=`; log heartbeat mỗi 3 s và mọi dòng nhận được; gửi `PING` → `PONG` |
| `usb` | Cổng USB HS (mặc định PID `0x5311`; đổi macro trong `r_usb.h` nếu dùng FS) | Cắm USB, mở COM (115200 8N1) → nhận banner; gửi `PING` → `PONG`; gửi dòng khác → `ECHO: ...`; log thay đổi line-coding và thống kê tx/rx |
| `ui` | Như `display` | LVGL + EEZ UI boot thẳng vào màn **`HOME`** (đã sửa `ui_init()`), sau đó tự chuyển màn mỗi 4 s; layout EEZ 320×240 được `lvgl_port_flush()` scale lên full 480×320; log tên màn hình; cảm ứng do LVGL xử lý (hiện chưa có action gắn với widget) |

## Ghi chú kỹ thuật

- `hal_entry.c` cũ (bring-up tất cả driver) được giữ tại
  `D:\workspace\spi_ek_ra6m5\backup\hal_entry_bringup_all.c.bak`.
- 10 file demo nằm trong `src\applications\src\r_demo_*.c`, khai báo trong `src\applications\inc\r_demo.h`.
- Nếu eA Studio regenerate makefile: chạy lại `python scripts\patch_e2studio_mk.py`; script này patch
  include/warning cho LVGL/EEZ và tự thêm các `r_demo_*.c` vào `Debug\src\applications\src\subdir.mk`.
- Các macro tùy chỉnh demo nằm trong `r_app_config.h`: `R_DEMO_IOPIN_FORCE_FALLBACK`,
  `R_DEMO_RTC_DEFAULT_*`, `R_DEMO_WIFI_AP_SSID`, `R_DEMO_WIFI_AP_PASSWORD`, `R_DEMO_WIFI_TCP_PORT`.
- **Màn LCD (mặc định 2.8" ILI9341 320×240 theo schematic `Smart_Relay_Display_v1.pdf`):** `r_ili9341.h` hỗ trợ 3 controller:
  `R_LCD_CTRL_ILI9488` (480×320, RGB666 3 byte/pixel), `R_LCD_CTRL_ST7796` (480×320, RGB565 2 byte/pixel),
  `R_LCD_CTRL_ILI9341` (320×240, RGB565, mặc định). `R_LCD_AUTO_DETECT=1`: sau reset driver đọc ID qua SPI
  (`0xD3` + `0x04`) và tự chọn controller; nếu không đọc được ID thì dùng `R_LCD_CONTROLLER` (mặc định
  `R_LCD_CTRL_ILI9341` cho board Smart Relay Display V1). Log RTT của demo `display`/`ui` in `LCD ID4` và `Auto-detected controller`.
  Cảm ứng 3.5" dùng scale tạm trong `r_touch.h` (`R_TOUCH_X_OUTPUT_SCALE`, `R_TOUCH_Y_OUTPUT_SCALE`); cần
  hiệu chuẩn lại 4 góc trên bàn (OPEN-009).
- **UI 480×320:** EEZ Studio vẫn thiết kế ở 320×240 (`screens.c` không đổi); `lvgl_port_flush()` scale vùng vẽ
  lên 480×320 (x ×1.5, y ×4/3) rồi stream ra ILI9488, cảm ứng được map ngược về 320×240. `ui_init()` đã đổi
  sang `loadScreen(SCREEN_ID_HOME)` để boot thẳng màn HOME.
- `display`/`ui`/`usb`/`rs485` không in log qua kênh nào khác ngoài RTT; nếu cần xem không cần J-Link,
  có thể cắm thêm USB CDC nhưng các demo này cố tình tách riêng đúng 1 driver để tránh nhiễu bring-up.
