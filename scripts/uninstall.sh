#!/usr/bin/env bash
# Giữ đường dẫn cũ; script gỡ thật nằm ở gốc repo.
exec "$(dirname -- "${BASH_SOURCE[0]}")/../uninstall.sh" "$@"
