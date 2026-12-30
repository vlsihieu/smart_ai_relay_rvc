# Smart Relay Ladder Editor (hướng dẫn)

Editor ladder phong cách GX Works2 cho Smart AI Relay (RA6M5). Chương trình gồm 15 trang GENIE (mỗi trang: 3 hàng × 4 tiếp điểm + 4 đầu ra, thành block 35 ký tự), truyền qua giao thức GENIE PC-LINK (USB CDC / RS485 qua WebSerial, hoặc board simulator có sẵn). Toàn bộ là HTML/CSS/JS tĩnh — không cần build, chỉ cần một server tĩnh để serve trang.

## Yêu cầu

- Trình duyệt hiện đại.
- Để nạp thật lên board: Chrome/Edge có Web Serial (>=89), trang phải chạy ở secure context (localhost hoặc HTTPS), board nối qua USB/RS-485 (cáp nối dây serial theo chuẩn GENIE PC-LINK, baud 19200 8N1).
- Tùy chọn: Node để chạy unit test (`node web/test.js`).

## Chạy

```powershell
cd web
python -m http.server 8000
```

Mở http://localhost:8000. (Trong môi trường này đã chạy sẵn server ở port 8000.)

## Quy trình từng bước (đúng flow Build → Download → Verify)

1. Chọn **Transport** (Virtual board hoặc USB serial (WebSerial)) và bấm **Connect**.
2. Lập chương trình ladder (xem "Cách lập chương trình").
3. Bấm **Build** (Convert): validate toàn bộ project và biên dịch 15 trang thành built image (checksum FNV-1a). Sửa bất kỳ ô nào cũng làm invalidate build (xóa built image).
4. Bấm **Download to board**: gửi ST (dừng chương trình đang chạy) rồi LW cho 15 trang từ bản build. Nếu chương trình đã sửa, phải Build lại trước khi Download.
5. Bấm **Verify vs board**: đọc lại từng trang bằng LR và so với built image; log ghi "matches built image" hoặc "DIFFERS".
6. Bấm **Upload from board** để đọc lại trang từ board vào editor.
7. Bấm **Monitor** để poll trạng thái tiếp điểm/coil (CR) và highlight element đang energized.

## Cách lập chương trình

Có nhiều cách:

- **Palette**: click một ô, chọn type (I/Q/M/T/C/R/G) và số (1..F) trên palette; chữ thường = tiếp điểm NC; SHORT/OPEN đặt tiếp điểm cố định/mở; ô đầu ra chỉ nhận coil Q/M.
- **Gõ lệnh dài (type bar)**: nhập ví dụ `I1 I2 i3 =Q1 =M2` rồi Enter. Chữ thường = NC; token bắt đầu `=` là coil (=Q1, =M2). Cursor điền tuần tự qua các trang (tự nhảy trang khi đầy trang).
- **Kéo thả**:
  - Kéo nút palette (type, số, SHORT, OPEN) thả vào ô để đặt phần tử.
  - Kéo một ô tiếp điểm/coil thả sang ô khác để di chuyển (chỉ cùng loại).
  - Kéo nhãn hàng (R1–R3) để tráo thứ tự hàng (comment đi theo hàng).
  - Kéo nút trang (PG01–PG0F) để tráo trang (lưu ý thứ tự quét M thay đổi).

Ví dụ drag-leader (minh họa) — trang PG01:

- Kéo nút palette `I1` (type I, số 1) thả vào ô R1C1.
- Kéo nút palette `i2` (type I, số 2, NC — chữ thường) thả vào ô R1C2.
- Kéo nút `SHORT` thả vào ô R1C3.
- Kéo nút coil `Q1` (coil Q, số 1) thả vào ô đầu ra 1.

Mỗi trang có đúng 3 hàng (R1–R3), mỗi hàng 4 ô tiếp điểm (không có R4, R5).
Kết quả trang PG01 (block 35 ký tự): `I1i2--  0        0        0Q1O O O `
(chữ thường `i2` = NC; `-` = short; ô R1C4 và các hàng R2, R3 trống;
đầu ra 2–4 trống).

Định nghĩa phần tử (phase 1):

- Mỗi trang = OR của 3 hàng; mỗi hàng = AND của 4 elements.
- `-` = short (luôn ON); trắng = open.
- Q outputs đi qua RULE arbitration; M outputs latch (aux coils đọc được bởi các trang/contact sau).
- Chữ thường (vd i3) = NC (ngược).

## Comment

- Comment từng ô: double-click vào ô.
- Comment từng hàng: dòng dưới mỗi hàng (input nằm dưới hàng).
- Comment trang: ô "Page comment".
- Comment chỉ lưu trong project JSON (Save) / localStorage (autosave), không truyền lên board.

## Bảng Device Watch / monitor

- Bảng I/Q/M/T/C/R/G hiển thị giá trị trực tuyến từ board.
- Bấm vào I/Q/M khi ở chế độ serial (có kết nối thật) để ghi xuống board (CW).
- Bấm vào một thiết bị để cross-reference: highlight mọi chỗ dùng thiết bị đó trong ladder và liệt kê vị trí.

## Simulator (Virtual board)

- Input I1–I12, relay Q1–Q8, M (aux coils).
- Có thể thao tác input/relay bằng các nút tương ứng.
- Simulator hỗ trợ MR/ST/RU/CL/FC/MW/PA/LR/LW/CR/CW/BR/BW/FR/FW (subset), cùng guard RUN/secret và mã lỗi như firmware. FR/FW nội dung dài tính chất ước lượng; BW G set analog value dùng cho PID source GENIE G.

## Điểm hỗ trợ và giới hạn (phase 1)

Hỗ trợ: palette, kéo thả, gõ lệnh dài, comment, watch table + cross-reference, simulator, build/checksum/verify/save built (.bin).

Giới hạn:

- V-digit (V-link) bị bỏ qua (rows đơn giản OR); tiếp điểm vi phân D/d không hỗ trợ.
- Ladder trên board chỉ lưu RAM (mất khi reset); persistence ladder lên Flash là việc firmware TODO.
- PID block (tồn tại trong firmware) chưa có GUI tương tác riêng trong web (chỉ qua GENIE G/BW G source).

## Định dạng trang

- 15 trang PG01–PG0F; mỗi trang là block 35 ký tự: 3 hàng × (4 tiếp điểm × 2 ký tự + 1 ký tự V) rồi 4 đầu ra × 2 ký tự.
- Ký tự: type (I/Q/M/T/C/R/G, chữ thường = NC) + số (1..F); `-` = short; trắng = open; đầu ra mặc định `O ` (open), coil như `Q1`.

## Lưu/Load project

- **Save** tải file `smart_relay_ladder.json`.
- Autosave: lưu tự vào localStorage (key `smartrelay_ladder_project_v1`).
- **Open** chọn file .json.

## Chạy unit test

```
node web/test.js
```

Các check: `parseInstructionTokens` (xác nhận token lệnh, NC, coil, lỗi), `buildImage` (15 trang × 35 ký tự, checksum FNV-1a quyết định), round-trip `compilePage`/`parsePage` (nguồn phần tử được giữ nguyên), `evalPage` (AND/OR của hàng, NC, Q/M energized).
