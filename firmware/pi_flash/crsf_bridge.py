#!/usr/bin/env python3
"""RC bridge on the CM5: STM32 sticks -> CRSF -> E77 (mLRS TX, JR pin5).

    STM32 USART1 --(A5 5A frames, 115200)--> /dev/ttyAMA0
    /dev/ttyAMA2 TXD2 = GPIO4 --R13--> E77 PB7 (mLRS JR pin5 CRSF in, 400000 baud)

mLRS expects the JR pin5 line inverted (idle low). The PL011 cannot invert, so the RP1 pad
output of GPIO4 is inverted with the io_bank0 OUTOVER field (needs root, /dev/mem).
Use --noninverted for an mLRS build made with -d MLRS_FEATURE_CRSF_NONINVERTED.

    sudo python3 crsf_bridge.py                     # defaults below
    sudo python3 crsf_bridge.py --noninverted --map 2,3,1,0,6,7,4,5 -v
Runs as the rc-crsf-bridge systemd service (see setup_pi.sh).

The bridge owns /dev/ttyAMA0, so it also shares the STM32 link with the LiteGCS app over loopback UDP:
every byte read from the STM32 is copied to 127.0.0.1:14660 (raw A5 5A frames: RC, STATUS, TEXT),
and every datagram received on 127.0.0.1:14661 is written to the STM32 (PING / CMD frames from the app).
"""
import argparse
import mmap
import os
import signal
import socket
import struct
import sys
import time

import serial

PF_RC = 0x01
RP1_IO_BANK0 = 0x1F000D0000          # RP1 io_bank0 seen from the BCM2712
OUTOVER_SHIFT = 12                   # GPIOn_CTRL bits 13:12: 0 normal, 1 invert, 2 low, 3 high


def crc8_d5(data, crc=0):
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0xD5) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def us_to_crsf(us):
    v = 992 + (us - 1500) * 8 // 5
    return 172 if v < 172 else 1811 if v > 1811 else v


def crsf_rc_frame(us16):
    bits = 0
    for i, us in enumerate(us16):
        bits |= us_to_crsf(us) << (11 * i)
    payload = bits.to_bytes(22, "little")
    body = bytes([0x16]) + payload
    return bytes([0xEE, len(body) + 1]) + body + bytes([crc8_d5(body)])


class PadInvert:
    """Invert (or restore) the pad output of one RP1 GPIO."""

    def __init__(self, gpio):
        self.off = 8 * gpio + 4
        fd = os.open("/dev/mem", os.O_RDWR | os.O_SYNC)
        self.m = mmap.mmap(fd, mmap.PAGESIZE, offset=RP1_IO_BANK0)
        os.close(fd)

    def _rd(self):
        return struct.unpack_from("<I", self.m, self.off)[0]

    def set(self, mode):
        v = self._rd()
        want = (v & ~(3 << OUTOVER_SHIFT)) | (mode << OUTOVER_SHIFT)
        if v != want:
            struct.pack_into("<I", self.m, self.off, want)
            return True
        return False


class StmParser:
    def __init__(self):
        self.buf = bytearray()
        self.crc_err = 0

    def feed(self, data):
        self.buf += data
        while True:
            i = self.buf.find(b"\xA5\x5A")
            if i < 0:
                del self.buf[:-1]
                return
            del self.buf[:i]
            if len(self.buf) < 5:
                return
            n = self.buf[3]
            if len(self.buf) < 5 + n:
                return
            body, crc = bytes(self.buf[2:4 + n]), self.buf[4 + n]
            if crc8_d5(body) == crc:
                yield body[0], body[2:]
                del self.buf[:5 + n]
            else:
                self.crc_err += 1
                del self.buf[:1]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--stm", default="/dev/ttyAMA0")
    ap.add_argument("--e77", default="/dev/ttyAMA2")
    ap.add_argument("--gpio", type=int, default=4, help="RP1 GPIO of the E77 CRSF line (TXD2)")
    ap.add_argument("--baud", type=int, default=400000)
    ap.add_argument("--noninverted", action="store_true", help="plain UART levels (mLRS CRSF_NONINVERTED build)")
    ap.add_argument("--map", default="2,3,1,0,6,7,4,5",
                    help="STM32 channel index for CRSF ch1..: STM32 order is JL_H JL_V JR_H JR_V AUX1 AUX2 SW1 SW2; "
                         "default = AETR mode 2 (roll=JR_H pitch=JR_V thr=JL_V yaw=JL_H), then SW1 SW2 AUX1 AUX2")
    ap.add_argument("--timeout", type=float, default=0.3, help="stop sending CRSF (mLRS failsafe) when the STM32 is silent")
    ap.add_argument("--share", type=int, default=14660,
                    help="loopback UDP port the STM32 byte stream is copied to (LiteGCS); 0 = off")
    ap.add_argument("--cmd-port", type=int, default=14661,
                    help="loopback UDP port whose datagrams are written to the STM32 (LiteGCS commands); 0 = off")
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args()
    cmap = [int(x) for x in a.map.split(",")]

    stm = serial.Serial(a.stm, 115200, timeout=0.02, exclusive=True)
    e77 = serial.Serial(a.e77, a.baud, timeout=0, exclusive=True)
    share = socket.socket(socket.AF_INET, socket.SOCK_DGRAM) if a.share else None
    cmd = None
    if a.cmd_port:
        cmd = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        cmd.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        cmd.bind(("127.0.0.1", a.cmd_port))
        cmd.setblocking(False)
    pad = PadInvert(a.gpio)
    mode = 0 if a.noninverted else 1
    pad.set(mode)

    def restore(*_):
        pad.set(0)
        sys.exit(0)

    signal.signal(signal.SIGTERM, restore)
    signal.signal(signal.SIGINT, restore)

    par = StmParser()
    t_rc = 0.0
    n_rc = n_tx = 0
    t_log = time.monotonic()
    last_ch = None
    print(f"crsf_bridge: {a.stm} -> {a.e77} @ {a.baud} {'non-inverted' if a.noninverted else 'inverted'}, map {cmap}",
          flush=True)
    while True:
        data = stm.read(256)
        if data and share:
            try:
                share.sendto(data, ("127.0.0.1", a.share))
            except OSError:
                pass                                  # nobody listening: fine
        while cmd:
            try:
                stm.write(cmd.recv(512))
            except BlockingIOError:
                break
            except OSError:
                break
        for t, p in par.feed(data):
            if t != PF_RC or len(p) != 30:
                continue
            ch = struct.unpack_from("<8H", p, 0)
            us = [ch[i] if 0 <= i < 8 else 1500 for i in cmap]
            us += [1500] * (16 - len(us))
            e77.write(crsf_rc_frame(us[:16]))
            t_rc = time.monotonic()
            n_rc += 1
            n_tx += 1
            last_ch = us[:8]
        now = time.monotonic()
        if now - t_log >= (2 if a.verbose else 30):
            if pad.set(mode):                       # something re-muxed the pin: re-apply
                print("crsf_bridge: pad inversion re-applied", flush=True)
            alive = now - t_rc < a.timeout
            print(f"crsf_bridge: rc {n_rc / (now - t_log):.0f} Hz  crsf sent {n_tx}  stm crc_err {par.crc_err}  "
                  f"{'ch ' + str(last_ch) if alive else 'NO STM32 DATA (failsafe)'}", flush=True)
            n_rc = n_tx = 0
            t_log = now


if __name__ == "__main__":
    main()
