#!/bin/bash
# One-time Pi (CM5) setup for the RC CM5 board. Safe to run again.
#   - config.txt: shutdown handshake with the STM32 (GPIO17 in, GPIO27 out), UART0/2/3
#   - packages: openocd (SWD flashing of STM32/E77), python3-serial (rcb_monitor.py)
set -euo pipefail
CFG=/boot/firmware/config.txt
MARK="# --- RC CM5 board ---"

if ! grep -qF "$MARK" "$CFG"; then
    sudo cp "$CFG" "$CFG.bak-$(date +%Y%m%d-%H%M%S)"
    sudo tee -a "$CFG" >/dev/null <<'EOF'

[all]
# --- RC CM5 board ---
# UART0 = GPIO14/15 <-> STM32 USART1 (/dev/ttyAMA0)
dtparam=uart0=on
# STM32 PB6 -> GPIO17: high = please shut down
dtoverlay=gpio-shutdown,gpio_pin=17,active_low=0,gpio_pull=down
# GPIO27 -> STM32 PB7: high while running, low once halted
gpio=27=op,dh
dtoverlay=gpio-poweroff,gpiopin=27,active_low=1
# E77 (mLRS): UART2 = GPIO4/5, UART3 = GPIO8/9
dtoverlay=uart2-pi5
dtoverlay=uart3-pi5
# --- end RC CM5 board ---
EOF
    echo "config.txt updated (backup kept), reboot needed"
else
    echo "config.txt already has the RC CM5 block"
fi

need=()
command -v openocd >/dev/null || need+=(openocd)
python3 -c 'import serial' 2>/dev/null || need+=(python3-serial)
if [ ${#need[@]} -gt 0 ]; then
    sudo apt-get update -qq && sudo apt-get install -y -qq "${need[@]}"
fi
here=$(cd "$(dirname "$0")" && pwd)
chmod +x "$here"/*.sh 2>/dev/null || true

# RC bridge: STM32 sticks -> CRSF -> E77 (mLRS JR pin5). Paths in the unit assume ~/rc of user "remote".
if [ -f "$here/rc-crsf-bridge.service" ]; then
    sed "s#/home/remote/rc#$here#" "$here/rc-crsf-bridge.service" | sudo tee /etc/systemd/system/rc-crsf-bridge.service >/dev/null
    sudo systemctl daemon-reload
    sudo systemctl enable --now rc-crsf-bridge.service
    sudo systemctl restart rc-crsf-bridge.service
fi

# LiteGCS (if installed): MAVLink from the E77 is on UART3; ttyAMA0 belongs to the bridge, ttyAMA2 to the E77 JR line
GCS=$HOME/.lite_gcs/config.json
if [ -f "$GCS" ]; then
    python3 - "$GCS" <<'PY'
import json, sys
p = sys.argv[1]; c = json.load(open(p))
c.update(connection_type="serial", serial_port="ttyAMA3", baud=115200, rc_port="")
json.dump(c, open(p, "w"), indent=4)
print("LiteGCS config:", c)
PY
fi
echo "openocd: $(openocd --version 2>&1 | head -1)"
python3 -c 'import serial; print("pyserial", serial.__version__)'
