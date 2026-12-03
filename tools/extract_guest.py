"""Reconstruct the guest's UART text from the QEMU/SystemC log.

SystemC's UartDevice prints "[UART TX] c" for every character without a newline,
and other stderr lines (IRQ events, warnings) are interleaved. This script pulls
the characters back out in order and writes a readable guest log.
"""
import re
import sys

src = sys.argv[1]
dst = sys.argv[2]

text = open(src, "r", encoding="utf-8", errors="replace").read()
out = []
for m in re.finditer(r"\[UART TX\] (\\n|<space>|.)", text):
    tok = m.group(1)
    out.append("\n" if tok == "\\n" else (" " if tok == "<space>" else tok))

guest = "".join(out)
with open(dst, "w", encoding="utf-8") as f:
    f.write(guest)

print(guest)
