#!/usr/bin/env python3
"""Captura a tela da placa pela USB: tools/shot.py saida.png [--port P] [--cmd "t 80 120"]"""
import argparse
import glob
import struct
import time

import serial
from PIL import Image

ap = argparse.ArgumentParser()
ap.add_argument("out", nargs="?")
ap.add_argument("--port", default=next(iter(glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/ttyACM*")), None))
ap.add_argument("--cmd", help="comando do console antes da captura")
ap.add_argument("--log", type=float, default=0, help="segundos lendo o log antes")
a = ap.parse_args()

s = serial.Serial()
s.port, s.baudrate, s.timeout, s.dtr, s.rts = a.port, 115200, 2, False, False  # sem reiniciar a placa
s.open()
end = time.time() + a.log
while time.time() < end:
    line = s.readline().decode("utf8", "replace").strip()
    if line:
        print(line)
if a.cmd:
    s.write((a.cmd + "\n").encode())
    time.sleep(0.8)
    print(s.read(s.in_waiting).decode("utf8", "replace").strip())
if a.out:
    s.reset_input_buffer()
    s.write(b"s")
    s.read_until(b"SHOT\n")
    px = []
    while len(px) < 320 * 480:
        run = s.read(4)
        if len(run) < 4:
            raise SystemExit("captura interrompida")
        n, c = struct.unpack("<HH", run)
        px += [((c >> 11) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31)] * n
    img = Image.new("RGB", (320, 480))
    img.putdata(px)
    img.transpose(Image.Transpose.ROTATE_90).save(a.out)
    print("salvo em", a.out)
