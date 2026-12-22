# Đối chiếu đặc tả và phép thử
Mỗi phép thử bắt đầu với hàng đợi rỗng. T01–T08 dùng C=128. T09 và T11 dùng C=4096. Sai bất kỳ điều kiện nào làm chương trình dừng và báo dòng kiểm tra. Các mã chưa chạy sau khi dừng không được tính đạt.

|Mã|Yêu cầu|Thao tác và tiêu chí đạt|
|---|---|---|
|T01|Hai minor, stream, đọc không chặn|Mở cả hai O_RDWR, O_NONBLOCK. Seek trả ESPIPE. Ghi G vào 1, đọc 0 vẫn EAGAIN, đọc 1 nhận G.|
|T02|Đọc FIFO, ghi lớn, vòng, poll, đầy|Ghi 100, lấy 90, ghi 150 chỉ nhận 118. Đọc 200 nhận đúng 128 byte thứ 90–217. Poll lần lượt OUT, IN+OUT, IN. Ghi lúc đầy trả EAGAIN.|
|T03|Ghi nhỏ và EFAULT|Còn 63 chỗ, ghi 64 trả EAGAIN. Sau khi xả, ghi 32 rồi dùng vùng vượt biên trang PROT_NONE cho cả hai chiều. Cả hai trả EFAULT và đọc lại đúng 32 byte.|
|T04|Đọc chặn, nhả khóa, đánh thức|Giữ writer, con đọc 1 byte. Sau 150 ms con chưa thoát. Cha ghi x, con nhận x và kết thúc trong 1 giây từ lúc cha bắt đầu ghi.|
|T05|Ghi chặn, nguyên tử|Đổ đầy. Con ghi 64 byte. Giải phóng 63 byte, con vẫn chờ. Thêm 1 byte, con hoàn tất. Đối chiếu 64 byte cũ rồi 64 byte mới.|
|T06|Tín hiệu|SIGALRM sau 150 ms, không SA_RESTART. Đọc rỗng còn writer và ghi đầy đều trả EINTR ở user space. Dữ liệu cũ nguyên vẹn.|
|T07|EOF|Con đóng bản sao writer, chờ đọc. Cha đóng writer cuối, con nhận 0. Ghi 3 byte rồi đóng, lấy đủ 3 trước EOF.|
|T08|Poll chặn|Cha poll IN tối đa 2 s. Con ghi p sau 150 ms. Cha nhận IN và đọc p.|
|T09|Đúng một lần, không trộn|4 writer và 4 reader, ít nhất 60 giây. So từng bản ghi 64 byte, đánh dấu bitmap theo cặp ID và số thứ tự, xả đến EOF. Mỗi writer có dữ liệu, missing, duplicate, mixed, extra đều bằng 0.|
|T10|Vòng đời module|Giữ fd 9 khi rmmod, yêu cầu thất bại. Đóng fd, gỡ thành công, hai node, class, đăng ký và module biến mất.|
|T11|Đối chứng lỗi|Bản DEMO_FAULT bật faulty, chạy cùng T04. Chỉ mã 42 do vượt ngưỡng mới được chấp nhận. Bản chính phải qua T04.|
|T12|An toàn kernel|Đặt dấu mốc trước khi nạp, lấy dmesg qua lúc gỡ, kiểm tra dấu mốc còn tồn tại và không có Oops, BUG:, WARNING: hoặc panic.|
