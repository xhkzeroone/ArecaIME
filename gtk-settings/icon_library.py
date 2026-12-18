"""Areca-owned SVG UI icons and user-selected desktop/tray artwork."""
from __future__ import annotations

import hashlib
import os
from pathlib import Path
import sys
import tempfile

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("GdkPixbuf", "2.0")
from gi.repository import GdkPixbuf, Gio, GLib, Gtk

ASSETS = Path(__file__).resolve().parent / "assets"
ORIGINAL_ICON = Path(__file__).resolve().parent.parent / "icons/hicolor/scalable/apps/areca-settings.svg"
APP_ID = "io.github.areca.Settings"
DEFAULT_TRAY_ICON = "org.fcitx.Fcitx5.fcitx-areca"
PRESETS = {
    "original": ("Areca gốc", ORIGINAL_ICON),
    "sprout": ("Mầm xanh", ASSETS / "mascots/sprout.svg"),
    "cat": ("Mèo mơ màng", ASSETS / "mascots/cat.svg"),
    "cloud": ("Mây rong chơi", ASSETS / "mascots/cloud.svg"),
    "flower": ("Hoa má hồng", ASSETS / "mascots/flower.svg"),
    "orange": ("Cam cười", ASSETS / "mascots/orange.svg"),
    "star": ("Sao lí lắc", ASSETS / "mascots/star.svg"),
    "cau": ("Trái cau", ASSETS / "mascots/cau.svg"),
    "flag": ("Cờ đỏ sao vàng", ASSETS / "mascots/flag.svg"),
    "nonla": ("Nón lá", ASSETS / "mascots/nonla.svg"),
    "banhmi": ("Bánh mì", ASSETS / "mascots/banhmi.svg"),
    "banhchung": ("Bánh chưng", ASSETS / "mascots/banhchung.svg"),
    "coffee": ("Cà phê sữa đá", ASSETS / "mascots/coffee.svg"),
}


def ui_icon(name: str, size: int = 20) -> Gtk.Image:
    image = Gtk.Image.new_from_gicon(Gio.FileIcon.new(Gio.File.new_for_path(str(ASSETS / "ui" / f"{name}-symbolic.svg"))))
    image.set_pixel_size(size)
    return image


def icon_button(name: str, tooltip: str) -> Gtk.Button:
    button = Gtk.Button()
    button.set_child(ui_icon(name))
    button.set_tooltip_text(tooltip)
    return button


def data_home() -> Path:
    return Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")


def atomic_write(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary = tempfile.mkstemp(prefix=f".{path.name}.", dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(data)
            handle.flush()
            os.fsync(handle.fileno())
        os.replace(temporary, path)
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)


def prepare_icon(source: Path, target: str) -> tuple[str, Path]:
    """Decode once and keep a self-contained, square PNG; never link the source."""
    if target not in {"Settings", "Tray"}:
        raise ValueError("Loại biểu tượng không hợp lệ")
    if source.stat().st_size > 16 * 1024 * 1024:
        raise ValueError("Chọn ảnh nhỏ hơn 16 MB")
    picture = GdkPixbuf.Pixbuf.new_from_file_at_scale(str(source), 256, 256, True)
    canvas = GdkPixbuf.Pixbuf.new(GdkPixbuf.Colorspace.RGB, True, 8, 256, 256)
    canvas.fill(0)
    picture.copy_area(0, 0, picture.get_width(), picture.get_height(), canvas,
                      (256 - picture.get_width()) // 2, (256 - picture.get_height()) // 2)
    success, payload = canvas.save_to_bufferv("png", [], [])
    if not success:
        raise ValueError("Không chuyển được ảnh thành biểu tượng")
    name = f"areca-{target.lower()}-{hashlib.sha256(payload).hexdigest()[:20]}"
    # Also provide the standard unthemed fallback for desktops whose hicolor
    # index does not list every size directory in the user's icon tree.
    atomic_write(data_home() / f"icons/{name}.png", payload)
    for size in (32, 64, 128, 256):
        scaled = canvas if size == 256 else canvas.scale_simple(size, size, GdkPixbuf.InterpType.BILINEAR)
        success, data = scaled.save_to_bufferv("png", [], [])
        if not success:
            raise ValueError("Không tạo được kích thước biểu tượng")
        atomic_write(data_home() / f"icons/hicolor/{size}x{size}/apps/{name}.png", data)
    if target == "Tray":
        write_en_variants(canvas, name)
    return name, data_home() / f"icons/hicolor/256x256/apps/{name}.png"


def desktop_entry(icon_name: str) -> tuple[Path, bytes]:
    # Desktop Exec syntax, not a shell command. Escape percent field codes too.
    def argument(value: str) -> str:
        escaped = ''.join('\\' + c if c in '\\"`$' else c for c in value)
        return '"' + escaped.replace('\\', '\\\\').replace('%', '%%') + '"'
    script = Path(__file__).resolve().parent / "areca_settings.py"
    text = (
        "[Desktop Entry]\nType=Application\nName=Areca Settings\n"
        "Name[vi]=Cài đặt Areca\n"
        f"Exec={argument(sys.executable)} {argument(str(script))}\n"
        f"Icon={icon_name}\nStartupWMClass={APP_ID}\n"
        "Terminal=false\nCategories=Settings;\nStartupNotify=true\n"
    )
    return data_home() / f"applications/{APP_ID}.desktop", text.encode()


def refresh_launcher_name() -> None:
    """Update labels in an existing per-user launcher from older releases."""
    path = data_home() / f"applications/{APP_ID}.desktop"
    try:
        content = path.read_text(encoding="utf-8")
    except OSError:
        return
    updated = content.replace("Name=Areca Settings (GTK)", "Name=Areca Settings")
    updated = updated.replace("Name[vi]=Cài đặt Areca (GTK)", "Name[vi]=Cài đặt Areca")
    if updated != content:
        try:
            atomic_write(path, updated.encode("utf-8"))
        except OSError:
            pass


EN_BADGE = ASSETS / "ui/en-badge.svg"


def write_en_variants(canvas: GdkPixbuf.Pixbuf, name: str) -> None:
    """Ghi bản `<name>-en` có nhãn EN để khay báo đang ở chế độ Redirect."""
    size = canvas.get_width()
    badged = canvas.copy()
    badge = GdkPixbuf.Pixbuf.new_from_file_at_scale(str(EN_BADGE), size, size, True)
    badge.composite(badged, 0, 0, size, size, 0, 0, 1, 1, GdkPixbuf.InterpType.BILINEAR, 255)
    english = f"{name}-en"
    success, payload = badged.save_to_bufferv("png", [], [])
    if not success:
        raise ValueError("Không tạo được biểu tượng EN")
    atomic_write(data_home() / f"icons/{english}.png", payload)
    for target_size in (32, 64, 128, 256):
        scaled = badged if target_size == size else badged.scale_simple(
            target_size, target_size, GdkPixbuf.InterpType.BILINEAR)
        success, data = scaled.save_to_bufferv("png", [], [])
        if not success:
            raise ValueError("Không tạo được kích thước biểu tượng EN")
        atomic_write(data_home() / f"icons/hicolor/{target_size}x{target_size}/apps/{english}.png", data)


def ensure_en_icon(name: str) -> bool:
    """Tạo bản EN cho icon khay đã chọn từ trước khi có tính năng này."""
    if not name or name.endswith("-en"):
        return False
    source = data_home() / f"icons/hicolor/256x256/apps/{name}.png"
    target = data_home() / f"icons/{name}-en.png"
    if target.exists() or not source.is_file():
        return False
    try:
        write_en_variants(GdkPixbuf.Pixbuf.new_from_file(str(source)), name)
    except (OSError, GLib.Error, ValueError):
        return False
    return True
