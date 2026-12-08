#!/bin/bash
# Chế độ kiosk cho tay điều khiển (Raspberry Pi OS, labwc):
#   * ảnh drone lúc boot (Plymouth, theme pix) thay cho chữ log kernel
#   * KHÔNG hiện desktop / thanh taskbar của Pi: labwc chỉ chạy LiteGCS
#     (qua litegcs-session.sh — tự cập nhật, chạy lại khi crash)
#   * app mở bằng animation drone rồi vào thẳng giao diện
#   * bấm ⏻ THOÁT trong app → desktop Pi hiện lại (để bảo trì)
#
#   ./tools/pi/install-kiosk.sh          cài (cần sudo cho phần boot splash)
#   ./tools/pi/install-kiosk.sh --undo   trả lại desktop như cũ
# Khởi động lại Pi để áp dụng.

set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
LABWC=/etc/xdg/labwc/autostart
DESKTOP="$HOME/.config/autostart/litegcs.desktop"
CMDLINE=/boot/firmware/cmdline.txt
THEME=/usr/share/plymouth/themes/pix
SPLASH="$HERE/boot-splash.png"

if [ "$1" = "--undo" ]; then
	[ -f "$LABWC.bak-kiosk" ] && sudo mv "$LABWC.bak-kiosk" "$LABWC"
	"$HERE/install-autoupdate.sh" >/dev/null   # autostart session, không kiosk
	[ -f "$THEME/splash.png.bak-kiosk" ] && sudo mv "$THEME/splash.png.bak-kiosk" "$THEME/splash.png"
	[ -f "$CMDLINE.bak-kiosk" ] && sudo mv "$CMDLINE.bak-kiosk" "$CMDLINE"
	sudo update-initramfs -u >/dev/null 2>&1 || true
	echo "Đã trả lại desktop Pi. Khởi động lại để áp dụng."
	exit 0
fi

chmod +x "$HERE/litegcs-session.sh" "$HERE/litegcs-update.sh"

# ── 1. labwc: bỏ desktop (pcmanfm-pi) + taskbar (wf-panel-pi) ─────────────
# Pi chạy `labwc -m`: autostart hệ thống VÀ của người dùng đều chạy, nên phải
# tắt hai dòng đó ngay trong /etc/xdg/labwc/autostart (giữ bản .bak-kiosk).
# kanshi (xoay màn) và lxsession-xdg-autostart (chạy litegcs.desktop) giữ nguyên.
[ -f "$LABWC.bak-kiosk" ] || sudo cp "$LABWC" "$LABWC.bak-kiosk"
sudo sed -i -E 's/^([^#].*(pcmanfm-pi|wf-panel-pi).*)$/# kiosk LiteGCS: \1/' "$LABWC"
# bản kiosk cũ từng tạo ~/.config/labwc/autostart → xoá để không chạy app 2 lần
if grep -qs litegcs-session "$HOME/.config/labwc/autostart"; then
	rm -f "$HOME/.config/labwc/autostart"
	[ -f "$HOME/.config/labwc/autostart.bak-kiosk" ] && mv "$HOME/.config/labwc/autostart.bak-kiosk" "$HOME/.config/labwc/autostart"
fi

# autostart XDG → litegcs-session.sh ở chế độ kiosk (THOÁT thì mở lại desktop)
"$HERE/install-autoupdate.sh" >/dev/null
sed -i "s|^Exec=.*|Exec=env LITEGCS_KIOSK=1 $HERE/litegcs-session.sh|" "$DESKTOP"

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

echo "Đã bật kiosk (desktop + taskbar tắt trong $LABWC)"
echo "Khởi động lại Pi để áp dụng (sudo reboot)."
