#!/usr/bin/env python3
"""画像を、E-Paper用の白黒(1ビット)のビットマップにして、C言語のヘッダーに書き出す。

使い方(プロジェクトのフォルダで):
    python tools/make_bitmap.py assets/alert_image.png 450 251 room_monitor/alert_image.h ALERT_IMG --mode threshold

--mode: dither(ディザ。色の濃淡を、点の密度で表す)、threshold(しきい値で、白黒に分ける。線画向き)
ビットマップは、1が黒、行は、左から右へ、上位ビットが先、1行は、(幅+7)/8 バイト。
プレビューは、assets/preview/ に PNG で書き出す。
"""
import argparse
from pathlib import Path

from PIL import Image, ImageOps

ROOT = Path(__file__).resolve().parent.parent
PREVIEW_DIR = ROOT / "assets" / "preview"


def convert(src, w, h, mode, threshold, crop_bottom=0):
    im = Image.open(src).convert("L")
    if crop_bottom:
        im = im.crop((0, 0, im.width, im.height - crop_bottom))  # 画像の下端の線などを、切り落とす
    im = ImageOps.autocontrast(im, cutoff=1)
    im = im.resize((w, h), Image.LANCZOS)
    if mode == "threshold":
        return im.point(lambda v: 255 if v > threshold else 0).convert("1")
    return im.convert("1")  # Floyd-Steinberg のディザ


def write_header(img, out, name):
    w, h = img.size
    row_bytes = (w + 7) // 8
    px = img.load()
    data = bytearray()
    for y in range(h):
        for bx in range(row_bytes):
            b = 0
            for bit in range(8):
                x = bx * 8 + bit
                if x < w and px[x, y] == 0:  # 黒の点が、1
                    b |= 0x80 >> bit
            data.append(b)
    lines = [
        "// 自動生成: tools/make_bitmap.py。編集しない",
        "#pragma once",
        "#include <stdint.h>",
        "",
        f"static const int {name}_W = {w};",
        f"static const int {name}_H = {h};",
        f"static const uint8_t {name}[] = {{",
    ]
    for i in range(0, len(data), 24):
        lines.append("  " + ",".join(f"0x{b:02X}" for b in data[i:i + 24]) + ",")
    lines.append("};")
    Path(out).write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    return len(data)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("width", type=int)
    ap.add_argument("height", type=int)
    ap.add_argument("out")
    ap.add_argument("name")
    ap.add_argument("--mode", choices=["dither", "threshold"], default="dither")
    ap.add_argument("--threshold", type=int, default=150)
    ap.add_argument("--crop-bottom", type=int, default=0, help="元の画像の下端を、このピクセル数、切り落とす")
    ap.add_argument("--preview", default=None, help="プレビューのPNGの名前(assets/preview/ の中)")
    a = ap.parse_args()
    img = convert(a.src, a.width, a.height, a.mode, a.threshold, a.crop_bottom)
    n = write_header(img, a.out, a.name)
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    prev = PREVIEW_DIR / (a.preview or f"{a.name.lower()}_{a.mode}.png")
    # 画面(792x272)に置いた見え方
    canvas = Image.new("1", (792, 272), 1)
    canvas.paste(img, (340, 10))
    canvas.convert("L").save(prev)
    print(f"書き出し: {a.out}({n} バイト)、プレビュー: {prev}")


if __name__ == "__main__":
    main()
