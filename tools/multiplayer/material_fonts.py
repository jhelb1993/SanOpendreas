"""Bake local font faces for SA-MP material text. Requires Pillow."""
import argparse
from pathlib import Path
import subprocess
from PIL import Image, ImageDraw, ImageFont


def bake(path):
    font = ImageFont.truetype(str(path), 20)
    while sum(font.getmetrics()) > 24 and font.size > 1:
        font = ImageFont.truetype(str(path), font.size - 1)
    widths = bytearray()
    masks = bytearray()
    for i in range(256):
        ch = bytes([i]).decode('cp1252', errors='replace') if i >= 32 else ' '
        tile = Image.new('L', (24, 24))
        ImageDraw.Draw(tile).text((0, font.getmetrics()[0]), ch, font=font, fill=255, anchor='ls')
        widths.append(min(255, round(font.getlength(ch))))
        masks.extend(tile.tobytes())
    return widths + masks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--system', action='store_true', help='resolve common names via fontconfig')
    for option in ('--font', '--bold'):
        parser.add_argument(option, action='append', default=[], metavar='NAME=FILE')
    args = parser.parse_args()
    faces = {}
    if args.system:
        for name in ('Arial', 'Arial Narrow', 'Courier New', 'Times New Roman',
                     'Verdana', 'Tahoma', 'Georgia', 'Comic Sans MS', 'Impact'):
            for bold in (False, True):
                query = name + (':width=condensed' if name == 'Arial Narrow' else '')
                path = subprocess.check_output(['fc-match', '-f', '%{file}', query +
                                                (':weight=bold' if bold else '')], text=True)
                faces[name, bold] = path
                print(name, 'bold' if bold else 'regular', path)
    for bold, options in enumerate((args.font, args.bold)):
        for spec in options:
            name, _, path = spec.partition('=')
            if not path or not name or not name.isascii() or len(name) > 63:
                parser.error('expected ASCII family name (1–63 bytes) and font file')
            faces[name, bool(bold)] = path
    if not 1 <= len(faces) <= 32:
        parser.error('supply 1–32 faces using --system, --font or --bold')
    cache = {}
    data = bytearray(b'MPF1') + bytes([len(faces)])
    for (name, bold), path in faces.items():
        if path not in cache:
            cache[path] = bake(path)
        data.extend(name.encode('ascii').ljust(64, b'\0') + bytes([bold]))
        data.extend(cache[path])
    args.output.write_bytes(data)


if __name__ == '__main__':
    main()
