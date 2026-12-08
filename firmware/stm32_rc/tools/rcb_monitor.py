#!/usr/bin/env python3
"""Read the STM32 binary link (USART1, 115200 8N1) on the Pi (/dev/ttyAMA0) or a USB-UART on J6 pins 8/10.

    python3 rcb_monitor.py /dev/ttyAMA0                 # live RC + STATUS
    python3 rcb_monitor.py COM7 --cmd "test"            # run a console command through the link
Needs: pip install pyserial
"""
import argparse
import struct
import sys
import time

import serial

PF_RC, PF_STATUS, PF_TEXT, PF_PING, PF_CMD = 0x01, 0x02, 0x03, 0x10, 0x11
BAT = ["NONE(USB)", "OK", "LOW", "CRITICAL"]
PWR = ["WAIT_ON", "ON", "SHUTDOWN", "PI_OFF", "RELEASE", "DEAD"]
RST = ["power-on", "NRST pin", "software", "watchdog", "brown-out", "other"]


def crc8_d5(data, crc=0):
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0xD5) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def frame(t, payload=b""):
    body = bytes([t, len(payload)]) + payload
    return b"\xA5\x5A" + body + bytes([crc8_d5(body)])


class Parser:
    def __init__(self):
        self.buf = bytearray()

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
                del self.buf[:1]


def show(t, p, args):
    if t == PF_RC and len(p) == 30 and not args.quiet_rc:
        ch = struct.unpack_from("<8H", p, 0)
        sw, seq = p[28], p[29]
        print(f"RC  L {ch[0]:4} {ch[1]:4}  R {ch[2]:4} {ch[3]:4}  P {ch[4]:4} {ch[5]:4}  "
              f"SW {ch[6]:4} {ch[7]:4}  bits {sw:04b}  seq {seq:3}", end="\r")
    elif t == PF_STATUS and len(p) == 20:
        pack, c1, c2, vdda, bs, ps, fl, rc, up, ver = struct.unpack("<4H4BIH2x", p)
        print(f"\nSTATUS pack {pack/1000:.2f}V cells {c1/1000:.2f}/{c2/1000:.2f}V {BAT[bs] if bs < 4 else bs}  "
              f"pwr {PWR[ps] if ps < 6 else ps}  pi_run {fl & 1} shdn {fl >> 1 & 1} pi_en {fl >> 2 & 1} "
              f"hold {fl >> 3 & 1} usb {fl >> 4 & 1}  VDDA {vdda}mV  up {up // 1000}s  "
              f"reset {RST[rc] if rc < 6 else rc}  fw {ver >> 8}.{ver & 0xFF}")
    elif t == PF_TEXT:
        sys.stdout.write(p.decode(errors="replace"))
        sys.stdout.flush()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--cmd", help="console command to send, e.g. 'status', 'test', 'cal start'")
    ap.add_argument("--quiet-rc", action="store_true", help="do not print RC frames")
    args = ap.parse_args()
    s = serial.Serial(args.port, args.baud, timeout=0.05)
    par = Parser()
    if args.cmd:
        args.quiet_rc = True
        s.write(frame(PF_CMD, args.cmd.encode()))
        t_end = time.time() + 1.5
        while time.time() < t_end:
            for t, p in par.feed(s.read(512)):
                if t == PF_TEXT:
                    show(t, p, args)
        return
    s.write(frame(PF_PING))
    try:
        while True:
            for t, p in par.feed(s.read(512)):
                show(t, p, args)
    except KeyboardInterrupt:
        print()


if __name__ == "__main__":
    main()
