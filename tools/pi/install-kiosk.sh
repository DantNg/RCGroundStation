#!/bin/bash
# Chế độ kiosk cho tay điều khiển (Raspberry Pi OS, labwc):
#   * ảnh drone lúc boot (Plymouth, theme pix) thay cho chữ log kernel
#   * KHÔNG hiện desktop / thanh taskbar của Pi: labwc chạy thẳng LiteGCS
#     (qua litegcs-session.sh — tự cập nhật, chạy lại khi crash)
#   * app mở bằng animation drone rồi vào thẳng giao diện
#   * bấm ⏻ THOÁT trong app → desktop Pi hiện lại (để bảo trì)
#
#   ./tools/pi/install-kiosk.sh          cài (cần sudo cho phần boot splash)
#   ./tools/pi/install-kiosk.sh --undo   trả lại desktop như cũ
# Khởi động lại Pi để áp dụng.

set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
LABWC="$HOME/.config/labwc/autostart"
CMDLINE=/boot/firmware/cmdline.txt
THEME=/usr/share/plymouth/themes/pix
SPLASH="$HERE/boot-splash.png"

if [ "$1" = "--undo" ]; then
	if [ -f "$LABWC.bak-kiosk" ]; then mv "$LABWC.bak-kiosk" "$LABWC"; else rm -f "$LABWC"; fi
	[ -f "$THEME/splash.png.bak-kiosk" ] && sudo mv "$THEME/splash.png.bak-kiosk" "$THEME/splash.png"
	[ -f "$CMDLINE.bak-kiosk" ] && sudo mv "$CMDLINE.bak-kiosk" "$CMDLINE"
	sudo update-initramfs -u >/dev/null 2>&1 || true
	echo "Đã trả lại desktop Pi. Khởi động lại để áp dụng."
	exit 0
fi

chmod +x "$HERE/litegcs-session.sh" "$HERE/litegcs-update.sh"

# ── 1. labwc: chỉ chạy kanshi (xoay / độ phân giải màn) + LiteGCS ─────────
# File autostart của người dùng thay hẳn /etc/xdg/labwc/autostart (pcmanfm-pi
# vẽ desktop, wf-panel-pi là taskbar, lxsession-xdg-autostart chạy
# ~/.config/autostart/*.desktop) → không còn desktop, không mở app hai lần.
mkdir -p "$(dirname "$LABWC")"
if [ -f "$LABWC" ] && ! grep -q litegcs-session "$LABWC" && [ ! -f "$LABWC.bak-kiosk" ]; then
	cp "$LABWC" "$LABWC.bak-kiosk"
fi
cat > "$LABWC" <<EOF
# LiteGCS kiosk (tools/pi/install-kiosk.sh) — gỡ: install-kiosk.sh --undo
/usr/bin/kanshi &
LITEGCS_KIOSK=1 $HERE/litegcs-session.sh &
EOF

# autostart XDG cũ vẫn trỏ vào session (dùng khi --undo / desktop thường)
"$HERE/install-autoupdate.sh" >/dev/null

# ── 2. ảnh boot: Plymouth theme pix + ảnh drone, ẩn chữ log ───────────────
if [ -d "$THEME" ] && [ -f "$SPLASH" ]; then
	[ -f "$THEME/splash.png.bak-kiosk" ] || sudo cp "$THEME/splash.png" "$THEME/splash.png.bak-kiosk"
	sudo cp "$SPLASH" "$THEME/splash.png"
	sudo plymouth-set-default-theme pix >/dev/null 2>&1 || true
	if [ -f "$CMDLINE" ]; then
		[ -f "$CMDLINE.bak-kiosk" ] || sudo cp "$CMDLINE" "$CMDLINE.bak-kiosk"
		line="$(head -n1 "$CMDLINE")"
		for tok in quiet splash logo.nologo vt.global_cursor_default=0 loglevel=3; do
			case " $line " in *" $tok "*) ;; *) line="$line $tok" ;; esac
		done
		echo "$line" | sudo tee "$CMDLINE" >/dev/null
	fi
	echo "Đang cập nhật initramfs (khoảng 1 phút)…"
	sudo update-initramfs -u >/dev/null 2>&1 || echo "  (update-initramfs lỗi — ảnh boot có thể chưa đổi)"
fi

echo "Đã bật kiosk: $LABWC"
echo "Khởi động lại Pi để áp dụng (sudo reboot)."
