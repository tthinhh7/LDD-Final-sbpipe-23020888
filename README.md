# sbpipe — Lưu Tiến Thịnh, 23020888
Ubuntu x86-64, Linux 7.0, 4 vCPU. Dùng máy ảo thử nghiệm. Cần sudo, gcc, pahole 1.31, make, git, kmod, udev và linux-headers tương ứng. Lưu simplebuf.c và Makefile gốc trong baseline/. Chạy từ thư mục gốc bằng tài khoản thường.

- bash start.sh tạo Git cục bộ, chạy kiểm thử, lưu log và đóng gói ../result.tgz kèm lịch sử sbpipe.bundle. Dùng trong thư mục mới.
- bash run.sh chạy lại toàn bộ, ghi đè logs/ của lần trước. Mã 0 khi tất cả tiêu chí đạt, kể cả việc phát hiện bản lỗi. Xem docs/tests.md.
- Biên dịch riêng bằng make -C driver rồi sudo insmod driver/sbpipe.ko capacity=4096. Gỡ bằng sudo rmmod sbpipe trước khi chạy script.
- capacity tối thiểu 64 để chứa được mọi ghi nguyên tử. Bản chuẩn không biên dịch nhánh lỗi. Đối chứng ngủ hữu hạn 1600 ms trong mutex ở sb_read để tái hiện chậm đánh thức, không tạo khóa chết vĩnh viễn.
- Đối chiếu baseline/simplebuf.c và driver/sbpipe.c bằng git diff --no-index. Giữ cấu trúc hai minor, major động, cdev, class và device. Thay data_size bằng head, tail, count và thêm hàng đợi, mutex, writers riêng. Cập nhật class_create cho kernel đích. Đọc chỉ cập nhật head sau khi sao chép thành công. Ghi dùng vùng tạm rồi mới đưa vào vòng.
- Xem logs/run.log, logs/demo.log và logs/dmesg.log. Kiểm tra log trước khi chia sẻ. Chỉ đưa hệ thống lên Git sau khi xác nhận quyền truy cập.
