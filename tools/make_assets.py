#!/usr/bin/env python3
"""samples.txt から main/assets.bin (画像) と main/samples.h (文) を作る。Pillow が必要。
画像: 4bit・16色。顔 128x78 を4枚(口を閉じる/半開き/開く/まばたき)、吹き出し 128x50 を (1+文の数) 枚"""
import os, sys
from PIL import Image, ImageDraw, ImageFont
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + "/"
FONT = os.environ.get("FONT", "/usr/share/fonts/truetype/bizud-gothic/BIZUDPGothic-Bold.ttf")
BG, BODY, SHADE, DARK, EYE, RED, BLACK, WHITE = (24,40,72), (176,196,212), (120,144,168), (32,44,60), (72,232,255), (255,96,80), (16,16,24), (255,255,255)
GRAY = [tuple(round(BLACK[k] + (255 - BLACK[k]) * i / 9) for k in range(3)) for i in range(1, 9)]
PAL = [BG, BODY, SHADE, DARK, EYE, RED, BLACK, WHITE] + GRAY
S = 4                                                   # 描画は4倍で行い、縮小してから16色へ
def new(h): im = Image.new("RGB", (128*S, h*S), BG); return im, ImageDraw.Draw(im)
def box(*v): return [x*S for x in v]
def pack(im):
    im = im.resize((128, im.height // S), Image.LANCZOS); o = bytearray(); px = im.load()
    for y in range(im.height):
        q = [min(range(16), key=lambda i: sum((a-b)**2 for a, b in zip(PAL[i], px[x, y]))) for x in range(128)]
        o += bytes(q[i] << 4 | q[i+1] for i in range(0, 128, 2))
    return bytes(o)
def face(mouth, blink=False):
    im, d = new(78)
    d.rectangle(box(62,2,66,14), fill=SHADE); d.ellipse(box(58,0,70,10), fill=RED)          # アンテナ
    for x in (13, 103): d.rounded_rectangle(box(x,32,x+12,56), 4*S, fill=SHADE)              # 耳
    d.rounded_rectangle(box(20,12,108,76), 12*S, fill=BODY); d.rounded_rectangle(box(27,19,101,69), 8*S, fill=DARK)
    for x in (46, 82):
        if blink: d.rounded_rectangle(box(x-8,34,x+8,37), 1*S, fill=EYE)
        else: d.ellipse(box(x-8,26,x+8,42), fill=EYE); d.ellipse(box(x-1,29,x+4,34), fill=BLACK)
    h = (2, 6, 12)[mouth]; d.rounded_rectangle(box(48,56-h/2,80,56+h/2), min(h/2,4)*S, fill=RED if mouth else EYE)
    return im
def bubble(text):
    im, d = new(50); d.polygon(box(56,38,74,38,64,49), fill=WHITE); d.rounded_rectangle(box(2,1,126,41), 9*S, fill=WHITE)
    lines = text.split("/")
    for size in range(20, 8, -1):
        f = ImageFont.truetype(FONT, size*S); w = max(d.textlength(l, font=f) for l in lines) / S
        if w <= 116 and len(lines)*(size+3) <= 38: break
    else: sys.exit("吹き出しに入りません: " + text)
    for i, l in enumerate(lines): d.text((64*S, (21 + (i-(len(lines)-1)/2)*(size+3))*S), l, font=f, fill=BLACK, anchor="mm")
    return im
VOICE = {"f": "ROVO_FEMALE", "m": "ROVO_MALE"}
def main():
    rows = [l.rstrip("\n").split("|") for l in open(R+"tools/samples.txt", encoding="utf-8") if l.strip() and l[0] != "#"]
    ims = [face(0), face(1), face(2), face(0, True), bubble("ボタンを押して！")] + [bubble(r[0]) for r in rows]
    open(R+"main/assets.bin", "wb").write(b"".join(map(pack, ims)))
    with open(R+"main/samples.h", "w", encoding="utf-8") as f:
        f.write("/* tools/make_assets.py が samples.txt から生成 */\n#include \"rovo_tts.h\"\nstatic const struct { const char *text; int voice; } SAMPLES[] = {\n" + "".join(f'    {{"{r[1]}", {VOICE[r[2] if len(r) > 2 else "f"]}}},\n' for r in rows) + "};\n")
        f.write("static const uint16_t PALETTE[16] = {" + ", ".join("0x%04X" % ((r >> 3) << 11 | (g >> 2) << 5 | b >> 3) for r, g, b in PAL) + "};\n")
    if len(sys.argv) > 1:                               # 確認用の一覧画像
        n = len(ims) - 4; sh = Image.new("RGB", (4*132, (n+3)//4*132))
        for i in range(n): x, y = i % 4*132, i//4*132; sh.paste(ims[4+i].resize((128,50)), (x,y)); sh.paste(ims[i % 4].resize((128,78)), (x,y+50))
        sh.save(sys.argv[1])
main()
