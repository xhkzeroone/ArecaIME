#!/bin/sh
# Chạy sau khi gói deb/rpm được cài hoặc nâng cấp (fpm --after-install).
# Bản cũ cài 99-uinput-areca.rules với GROUP=input. Nâng cấp gói tự xoá file
# của chính gói, nhưng file sót lại từ cmake --install thì không gói nào sở
# hữu: xoá nó, và giữ nguyên nếu một gói khác (bản Areca kia) còn sở hữu.
owned_by_package() {
  for path in "$1" "/usr$1" "${1#/usr}"; do
    if command -v dpkg-query >/dev/null 2>&1 && dpkg-query -S "$path" >/dev/null 2>&1; then return 0; fi
    if command -v rpm >/dev/null 2>&1 && rpm -qf "$path" >/dev/null 2>&1; then return 0; fi
  done
  return 1
}

for rule in /usr/lib/udev/rules.d/99-uinput-areca.rules \
            /lib/udev/rules.d/99-uinput-areca.rules \
            /etc/udev/rules.d/99-uinput-areca.rules; do
  [ -e "$rule" ] || continue
  owned_by_package "$rule" || rm -f "$rule"
done

# Rule uaccess mới chỉ áp vào thiết bị khi có sự kiện udev: trigger để phiên
# đang mở có quyền ngay, không cần reboot.
if command -v udevadm >/dev/null 2>&1; then
  udevadm control --reload-rules >/dev/null 2>&1 || true
  udevadm trigger --action=change --subsystem-match=misc --sysname-match=uinput >/dev/null 2>&1 || true
  udevadm trigger --action=change --subsystem-match=input >/dev/null 2>&1 || true
fi

# Installer và hướng dẫn bản cũ thêm user vào nhóm input. Gói không tự gỡ vì
# công cụ khác có thể cần nhóm này; chỉ cảnh báo tài khoản người dùng thật.
input_users=""
for user in $(getent group input 2>/dev/null | cut -d: -f4 | tr ',' ' '); do
  uid=$(id -u "$user" 2>/dev/null) || continue
  [ "$uid" -ge 1000 ] && [ "$uid" -lt 60000 ] || continue
  input_users="$input_users $user"
done
if [ -n "$input_users" ]; then
  cat <<EOF
==> Areca: CẢNH BÁO BẢO MẬT
    Tài khoản sau đang ở nhóm input:$input_users
    Nhóm này cho mọi ứng dụng của tài khoản đọc được toàn bộ phím gõ, kể cả mật khẩu.
    Areca bản cũ có thể đã thêm vào; bản này không còn cần nhóm input.
    Nếu không công cụ nào khác cần (keyd, kanata, input-remapper, ydotool...), hãy chạy:
        sudo gpasswd -d <tên-tài-khoản> input
    rồi đăng xuất và đăng nhập lại.
EOF
fi
exit 0
