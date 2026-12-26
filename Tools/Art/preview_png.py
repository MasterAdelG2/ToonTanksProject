"""Writes PNG files with nothing but the standard library."""

import struct
import zlib


def _save(path, width, height, kind, channels, data):
    stride = width * channels
    raw = b"".join(b"\0" + data[y * stride:(y + 1) * stride] for y in range(height))

    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, kind, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def save_rgba(path, width, height, data):
    _save(path, width, height, 6, 4, data)


def save_rgb(path, width, height, data):
    _save(path, width, height, 2, 3, data)
