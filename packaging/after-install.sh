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
exit 0
