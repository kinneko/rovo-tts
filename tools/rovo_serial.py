#!/usr/bin/env python3
"""実機と通信する: rovo_serial.py PORT "かな" [out.wav] / rovo_serial.py PORT :bench
out.wav を付けると、実機で合成した波形をPCに保存する(スピーカー不要)。
PORT は /dev/ttyACM0 のほか socket://localhost:5555 (QEMU) も使える。pyserial が必要。"""
import base64, sys, time, wave
import serial

def main():
    if len(sys.argv) < 3: sys.exit(__doc__)
    port, text, out = sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else None
    s = serial.serial_for_url(port, 115200, timeout=1)
    s.write(b"\n"); time.sleep(.3); s.reset_input_buffer()      # 途中まで届いた行を流す
    s.write(((":wav " if out else "") + text + "\n").encode())
    need = 2 if text == ":bench" else 1; pcm = None; data = b""; rate = 24000; end = time.time() + 120
    while time.time() < end:
        l = s.readline().decode("utf-8", "replace").strip()
        if not l: continue
        if l.startswith("PCM "): rate = int(l[4:]); pcm = True
        elif l == "END": pcm = False
        elif pcm: data += base64.b64decode(l, validate=True)
        else:
            print(l)
            if l.startswith("ERR"): sys.exit(1)
            if l.startswith("OK"):
                need -= 1
                if not need: break
    else: sys.exit("応答がありません")
    if out:
        with wave.open(out, "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(data)
        print(f"{out}: {len(data)/2/rate:.2f}秒")

main()
