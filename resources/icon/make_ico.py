"""Assemble cdplat-in3d.ico à partir des PNG rendus depuis les SVG.

Usage : python make_ico.py <dossier des PNG> <sortie.ico>
Le dossier contient 16.png, 20.png, ... 256.png (rendus de cdplat-in3d-small.svg
jusqu'à 32 px, de cdplat-in3d.svg au-delà). Chaque image est stockée en PNG dans
le fichier .ico, format lu par Windows depuis Vista.
"""
import pathlib
import struct
import sys

SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)


def main(source: str, output: str) -> None:
    images = [pathlib.Path(source, f"{size}.png").read_bytes() for size in SIZES]
    header = struct.pack("<HHH", 0, 1, len(images))
    offset = len(header) + 16 * len(images)
    entries = b""
    for size, data in zip(SIZES, images):
        assert data[:8] == b"\x89PNG\r\n\x1a\n", size
        width, height = struct.unpack(">II", data[16:24])
        assert (width, height) == (size, size), (size, width, height)
        # 0 signifie 256 dans l'en-tête ICO
        entries += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32,
                               len(data), offset)
        offset += len(data)
    pathlib.Path(output).write_bytes(header + entries + b"".join(images))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
