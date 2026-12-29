#!/usr/bin/env python3
"""漢字かな交じりの文を、rovo-tts の読み (かな+アクセント記号) に変換する。pip install pyopenjtalk が必要。
使い方: yomi.py "充電が終わりました。"  /  yomi.py < 文章.txt     (1文ごとに1行で出力)
Pythonから: from yomi import yomi; yomi("充電が終わりました。") -> ["じゅーでんが/おわりま'した。"]"""
import re, sys
import pyopenjtalk

MAX = 120                                               # 1行の音数の上限 (rovo-tts は句読点込みで128まで)
MAXP = 20                                               # 1行の句の数の上限 (声の高さの指令が64個まで、1句に最大3個)
MORA = re.compile(r"[ァ-ヴ][ァィゥェォャュョヮ]?|ー")
PAUSE = {"、": "、", "，": "、", ",": "、", "。": "。", "．": "。", "！": "。", "!": "。", "？": "?", "?": "?"}

def phrase(moras, acc):                                 # acc 音目の後ろに ' を置く。0 は平板
    s = "".join(chr(ord(c) - 0x60) if "ァ" <= c <= "ヴ" else c for c in "".join(moras[:acc] + ["'"] * (0 < acc <= len(moras)) + moras[acc:]))
    return s, len(moras)

def yomi(text):
    text = re.sub(r"\s*\n\s*", "。", text.strip())
    units, cur, acc = [], [], 0                         # units: (句, 音数) か 句読点
    def close():
        nonlocal cur
        if cur: units.append(phrase(cur, acc))
        cur = []
    for n in pyopenjtalk.run_frontend(text):
        p = n["pron"].replace("’", "")                  # ’ は無声化の印。rovo-tts ではアクセント記号になるので消す
        m = MORA.findall(p)
        while m and m[0] == "ー" and not cur: m = m[1:]  # 伸ばす相手がない「ー」
        if not m:
            q = PAUSE.get(n["string"]) or PAUSE.get(p)
            if q: close(); units.append(q)
            continue
        if n["chain_flag"] != 1 or not cur: close(); acc = n["acc"]
        cur += m
    close()
    out, line, cnt, np = [], "", 0, 0
    def flush():
        nonlocal line, cnt, np
        if line: out.append(line if line[-1] in "。?" else line.rstrip("、") + "。")
        line, cnt, np = "", 0, 0
    for u in units:
        if isinstance(u, str):
            if line and line[-1] not in "、。?": line += u; cnt += 1
            elif u == "?" and not line and out: out[-1] = out[-1][:-1] + "?"        # 「！？」
            if u != "、": flush()
            continue
        if cnt + u[1] > MAX or np >= MAXP: flush()      # 長すぎる文は句の切れ目で分ける
        line += ("/" if line and line[-1] != "、" else "") + u[0]; cnt += u[1]; np += 1
    flush()
    return out

if __name__ == "__main__":
    for l in yomi(" ".join(sys.argv[1:]) if len(sys.argv) > 1 else sys.stdin.read()): print(l)
