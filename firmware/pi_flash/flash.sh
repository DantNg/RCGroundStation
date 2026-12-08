#!/bin/bash
# Flash the STM32F401 (Black Pill) or the E77 (STM32WLE5, mLRS) from the CM5 over SWD (OpenOCD linuxgpiod).
#   ./flash.sh stm32 firmware.elf|.hex|.bin
#   ./flash.sh e77   mlrs-tx.elf|.hex|.bin
#   ./flash.sh e77 probe              connect only, print chip info / protection
#   HOLD=1 ./flash.sh e77 fw.hex      after flashing keep the E77 in reset (no RF yet); release: ./flash.sh e77 release
# Board wiring (all through 1k series resistors):
#   STM32: SWCLK GPIO24, SWDIO GPIO25, (NRST GPIO23 via R19 - removed on v1.5: it reset the STM32 at CM5 power-up,
#          so the STM32 is flashed with a software reset, no connect-under-reset)
#   E77  : SWCLK GPIO26, SWDIO GPIO6,  NRST GPIO13  (connect under reset: needed, mLRS remaps the SWD pins' use)
#   GPIO22 = PI_KEEP: while high, both power switches (Pi 5 V and the STM32 latch) stay on by hardware,
#   so halting/resetting the STM32 cannot cut the Pi. It is ALWAYS released at the end (trap).
# Needs: sudo apt install openocd   (0.12+, built with linuxgpiod)
# .bin files are written at 0x08000000.
set -euo pipefail
target=${1:?stm32|e77}; arg=${2:?firmware file|probe|release}
CHIP=${GPIOCHIP:-0}          # CM5/Pi 5 RP1 header GPIOs: gpiochip0 on current kernels (gpiochip4 on old 6.1 kernels)

case $target in
  stm32) clk=24; dio=25; rst=23; cfg=target/stm32f4x.cfg; rcfg="none" ;;
  e77)   clk=26; dio=6;  rst=13; cfg=target/stm32wlx.cfg; rcfg="srst_only srst_nogate connect_assert_srst" ;;
  *) echo "target must be stm32 or e77"; exit 1 ;;
esac

if [[ $arg == release ]]; then
  pinctrl set $rst ip pn; echo "$target NRST released"; exit 0
fi

keep_off() { pinctrl set 22 ip pd; }
trap keep_off EXIT
pinctrl set 22 op dh         # hold the power switches
sleep 0.1

common=(
  -c "adapter driver linuxgpiod"
  -c "adapter gpio swclk $clk -chip $CHIP"
  -c "adapter gpio swdio $dio -chip $CHIP"
)
[[ $target == e77 ]] && common+=(-c "adapter gpio srst $rst -chip $CHIP")
common+=(-c "transport select swd" -c "adapter speed 1000" -c "reset_config $rcfg" -f "$cfg")

if [[ $arg == probe ]]; then
  openocd "${common[@]}" -c "init" -c "reset halt" -c "targets" \
    -c "flash probe 0" -c "flash info 0" -c "reset run" -c "shutdown" || true
else
  file=$(readlink -f "$arg")
  addr=""; [[ $file == *.bin ]] && addr=" 0x08000000"
  if [[ ${HOLD:-0} == 1 ]]; then
    openocd "${common[@]}" -c "program {$file} verify exit$addr"
    pinctrl set $rst op dl     # keep it in reset until "./flash.sh $target release"
    echo "flashed, $target held in reset"
  else
    openocd "${common[@]}" -c "program {$file} verify reset exit$addr"
  fi
fi

# The STM32 firmware sees PI_RUNNING (GPIO27) high at boot and re-asserts PWR_HOLD + PI_EN by itself;
# give it a moment before releasing PI_KEEP.
sleep 1
echo "done: $target"
