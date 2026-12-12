#!/usr/bin/env python3
"""画面の文字(日本語を含む)を、TTFフォントから、1ビットのビットマップにして、C言語のヘッダーに書き出す。

使い方(プロジェクトのフォルダで):
    python tools/make_jp_font.py

文言を変えたら、tools/ui_text.txt を編集して、もう一度、実行する。
文字の形は、Noto Sans JP(SIL Open Font License 1.1)から作る。
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
FONT_PATH = r"C:\Windows\Fonts\NotoSansJP-Bold.ttf"
TEXT_FILE = ROOT / "tools" / "ui_text.txt"
OUT_HEADER = ROOT / "room_monitor" / "jpfont.h"
PREVIEW = ROOT / "assets" / "preview" / "font_preview.png"

# 文字の大きさ(em、ピクセル)。L=左の列の数字と文字、S=小さな文字(単位、日付、状態)
STYLES = {"L": 50, "S": 28}
MARGIN = 3          # 字がはみ出す分の余白(ピクセル)
THRESHOLD = 110     # 白黒に分けるしきい値(0〜255)


def collect_chars():
    chars = {chr(c) for c in range(0x20, 0x7F)}
    for line in TEXT_FILE.read_text(encoding="utf-8").splitlines():
        if line.lstrip().startswith("#"):
            continue
        chars.update(ch for ch in line if not ch.isspace())
    chars.add(" ")
    return sorted(chars, key=ord)


def render_style(name, size, chars):
    font = ImageFont.truetype(FONT_PATH, size)
    ascent, descent = font.getmetrics()
    height = ascent + descent
    digit_adv = max(int(round(font.getlength(d))) for d in "0123456789")
    glyphs = []
    blob = bytearray()
    for ch in chars:
        adv = int(round(font.getlength(ch)))
        if ch in "0123456789":
            adv = digit_adv  # 数字は、同じ幅にそろえる(桁がずれないように)
        w = adv + 2 * MARGIN
        img = Image.new("L", (w, height), 0)
        draw = ImageDraw.Draw(img)
        x_off = MARGIN
        if ch in "0123456789":
            x_off += (digit_adv - int(round(font.getlength(ch)))) // 2
        draw.text((x_off, 0), ch, font=font, fill=255, anchor="la")
        row_bytes = (w + 7) // 8
        offset = len(blob)
        px = img.load()
        for y in range(height):
            for bx in range(row_bytes):
                b = 0
                for bit in range(8):
                    x = bx * 8 + bit
                    if x < w and px[x, y] >= THRESHOLD:
                        b |= 0x80 >> bit
                blob.append(b)
        glyphs.append((ord(ch), adv, w, offset))
    return {"name": name, "size": size, "ascent": ascent, "height": height,
            "glyphs": glyphs, "blob": bytes(blob), "font": font}


def write_header(styles):
    lines = [
        "// 自動生成: tools/make_jp_font.py。編集しない(文言は tools/ui_text.txt を編集して、再生成する)",
        "// 文字の形は Noto Sans JP(SIL Open Font License 1.1)から作成",
        "#pragma once",
        "#include <stdint.h>",
        "",
        "struct JpGlyph {",
        "  uint16_t code;    // Unicodeの番号",
        "  uint8_t adv;      // 次の文字までの送り幅(ピクセル)",
        "  uint8_t w;        // ビットマップの幅(両側の余白を含む)",
        "  uint32_t offset;  // ビットマップの位置",
        "};",
        "",
        "struct JpFont {",
        "  const JpGlyph *glyphs;",
        "  int count;",
        "  const uint8_t *bitmap;",
        "  int height;",
        "  int ascent;",
        "  int margin;",
        "};",
        "",
    ]
    for s in styles:
        n = s["name"]
        lines.append(f"// スタイル {n}: em {s['size']}px、高さ {s['height']}px、ベースラインまで {s['ascent']}px、文字数 {len(s['glyphs'])}")
        lines.append(f"static const JpGlyph JP_{n}_GLYPHS[] = {{")
        for code, adv, w, off in s["glyphs"]:
            lines.append(f"  {{0x{code:04X}, {adv}, {w}, {off}}},")
        lines.append("};")
        lines.append(f"static const uint8_t JP_{n}_BITMAP[] = {{")
        blob = s["blob"]
        for i in range(0, len(blob), 24):
            lines.append("  " + ",".join(f"0x{b:02X}" for b in blob[i:i + 24]) + ",")
        lines.append("};")
        lines.append(
            f"static const JpFont JP_FONT_{n} = {{JP_{n}_GLYPHS, {len(s['glyphs'])}, JP_{n}_BITMAP, {s['height']}, {s['ascent']}, {MARGIN}}};")
        lines.append("")
    OUT_HEADER.write_text("\n".join(lines), encoding="utf-8", newline="\n")


def draw_preview(styles):
    """ファームウェアと同じ手順(ビットマップを黒で重ねる)で、画面の見え方を、PNGにする。状態の表示は、一番長い「換気」"""
    by_name = {s["name"]: s for s in styles}

    def glyph_of(s, ch):
        for code, adv, w, off in s["glyphs"]:
            if code == ord(ch):
                return adv, w, off
        return None

    def blit(img, s, x, base, text, ink):
        for ch in text:
            g = glyph_of(s, ch)
            if g is None:
                continue
            adv, w, off = g
            row_bytes = (w + 7) // 8
            top = base - s["ascent"]
            for row in range(s["height"]):
                for col in range(w):
                    if s["blob"][off + row * row_bytes + col // 8] & (0x80 >> (col % 8)):
                        xx, yy = x - MARGIN + col, top + row
                        if 0 <= xx < img.width and 0 <= yy < img.height:
                            img.putpixel((xx, yy), ink)
            x += adv
        return x

    L, S = by_name["L"], by_name["S"]
    img = Image.new("1", (792, 272), 1)
    xd = blit(img, S, 16, 60, "12/05(土)", 0)       # 日付は小さく
    blit(img, L, xd + 12, 60, "21:37", 0)            # 時刻は大きく
    rows = [("CO2 759", "ppm", 124), ("気温 20.6℃", None, 188), ("湿度 46.7％", None, 252)]
    for text, unit, base in rows:
        x = blit(img, L, 16, base, text, 0)
        if unit:
            blit(img, S, x + 8, base, unit, 0)
    blit(img, S, 340, 34, "換気(1000以上) (´・ω・｀)ｶﾝｷｼﾛ", 0)
    vals = [520, 540, 600, 700, 760, 820, 900, 980, 1050, 1120, 1180, 1500, 1900, 1100, 2000]
    for i, v in enumerate(vals):
        h = min(max(4, (v - 400) * 216 // 1600), 256 - 48)
        x0 = 340 + i * 28
        for yy in range(256 - h, 257):
            for xx in range(x0, x0 + 21):
                img.putpixel((xx, yy), 0)
    PREVIEW.parent.mkdir(parents=True, exist_ok=True)
    img.convert("L").save(PREVIEW)


def main():
    if not Path(FONT_PATH).exists():
        sys.exit(f"フォントが見つかりません: {FONT_PATH}")
    chars = collect_chars()
    styles = [render_style(n, sz, chars) for n, sz in STYLES.items()]
    write_header(styles)
    draw_preview(styles)
    kb = OUT_HEADER.stat().st_size / 1024
    print(f"文字数 {len(chars)}、書き出し: {OUT_HEADER}({kb:.0f} KB)")
    for s in styles:
        print(f"  スタイル {s['name']}: em {s['size']}px、高さ {s['height']}px、ビットマップ {len(s['blob'])} バイト")
    print(f"プレビュー: {PREVIEW}")


if __name__ == "__main__":
    main()
