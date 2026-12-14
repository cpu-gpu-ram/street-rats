#!/usr/bin/env python3
"""Build a narrated devlog video from B-roll footage + a script.

  .venv/bin/python demo/compose.py street   ->  demo/out/street-rats-devlog.mp4 (+ .srt)
  .venv/bin/python demo/compose.py neon     ->  demo/out/neon-rift-devlog.mp4 (+ .srt)

Voice: local Kokoro TTS (af_heart). Captions burned in with libass. Code cards are drawn with Pillow.
"""
import hashlib
import json
import os
import re
import subprocess
import sys

import numpy as np
import soundfile as sf
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
CACHE = os.path.join(HERE, "cache")
OUT = os.path.join(HERE, "out")
W, H, FPS = 1920, 1080, 30
SR = 48000
GAP_LINE, GAP_SECTION = 0.25, 0.6
GAME_VOL_UNDER_VOICE, GAME_VOL_CARD = 0.22, 0.9

F_CODE = "/usr/share/fonts/TTF/Hack-Regular.ttf"
F_CODE_B = "/usr/share/fonts/TTF/Hack-Bold.ttf"
F_UI = "/usr/share/fonts/noto/NotoSans-Bold.ttf"


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode != 0:
        sys.stderr.write(" ".join(cmd) + "\n" + r.stderr[-3000:])
        raise SystemExit(1)
    return r.stdout


# ------------------------------------------------------------------ footage
def load_shots(log_path, total):
    shots = {}
    order = []
    for line in open(log_path):
        m = re.match(r"SHOT (\S+) ([\d.]+)", line)
        if m:
            shots[m.group(1)] = float(m.group(2))
            order.append(m.group(1))
    ends = {}
    for i, n in enumerate(order):
        ends[n] = shots[order[i + 1]] if i + 1 < len(order) else total
    return shots, ends


def probe_duration(path):
    return float(run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", path]).strip())


# ------------------------------------------------------------------ voice
_kokoro = None


def tts(text):
    global _kokoro
    os.makedirs(os.path.join(CACHE, "tts"), exist_ok=True)
    key = hashlib.sha1(("af_heart|1.0|" + text).encode()).hexdigest()[:16]
    path = os.path.join(CACHE, "tts", key + ".wav")
    if not os.path.exists(path):
        if _kokoro is None:
            from kokoro_onnx import Kokoro
            _kokoro = Kokoro(os.path.join(ROOT, "models", "kokoro-v1.0.onnx"), os.path.join(ROOT, "models", "voices-v1.0.bin"))
        samples, sr = _kokoro.create(text, voice="af_heart", speed=1.0, lang="en-us")
        samples = np.asarray(samples, dtype=np.float32)
        if sr != SR:  # linear resample is fine for speech at these rates
            t = np.arange(int(len(samples) * SR / sr)) * sr / SR
            samples = np.interp(t, np.arange(len(samples)), samples).astype(np.float32)
        # trim silence at the ends
        nz = np.nonzero(np.abs(samples) > 0.01)[0]
        if len(nz):
            samples = samples[max(0, nz[0] - 800): nz[-1] + 2400]
        sf.write(path, samples, SR)
    data, _ = sf.read(path, dtype="float32")
    return data


# ------------------------------------------------------------------ drawing
KW = set("""if else for while return float int bool auto const void struct case break continue true false
static switch do long double unsigned char vec3 vec2 uniform in out""".split())
C_BG = (13, 12, 24)
C_PANEL = (20, 19, 36)
C_TEXT = (205, 210, 235)
C_KW = (255, 92, 190)
C_NUM = (255, 196, 92)
C_COM = (110, 118, 150)
C_STR = (130, 230, 160)
C_FN = (110, 200, 255)
C_HI = (60, 44, 96)
C_ACC = (255, 70, 180)
C_ACC2 = (80, 220, 255)


def tokens(line):
    i = 0
    out = []
    while i < len(line):
        if line.startswith("//", i):
            out.append((line[i:], C_COM))
            break
        c = line[i]
        if c == '"':
            j = line.find('"', i + 1)
            j = len(line) - 1 if j < 0 else j
            out.append((line[i:j + 1], C_STR))
            i = j + 1
        elif c.isdigit() or (c == "." and i + 1 < len(line) and line[i + 1].isdigit()):
            m = re.match(r"[\d.]+f?", line[i:])
            out.append((m.group(0), C_NUM))
            i += len(m.group(0))
        elif c.isalpha() or c == "_":
            m = re.match(r"[A-Za-z_]\w*", line[i:])
            w = m.group(0)
            nxt = line[i + len(w): i + len(w) + 1]
            col = C_KW if w in KW else C_FN if nxt == "(" else C_TEXT
            out.append((w, col))
            i += len(w)
        else:
            out.append((c, C_TEXT))
            i += 1
    return out


def fonts():
    return {
        "code": ImageFont.truetype(F_CODE, 22),
        "code_b": ImageFont.truetype(F_CODE_B, 22),
        "label": ImageFont.truetype(F_UI, 34),
        "small": ImageFont.truetype(F_UI, 24),
    }


def draw_label(d, f, label, game_title):
    d.text((44, 40), label, font=f["label"], fill=(255, 255, 255))
    tw = d.textlength(label, font=f["label"])
    d.rectangle([44, 88, 44 + tw, 92], fill=C_ACC)
    d.text((W - 44 - d.textlength(game_title, font=f["small"]), 48), game_title, font=f["small"], fill=(150, 150, 190))


def card_png(path, label, game_title, card):
    f = fonts()
    im = Image.new("RGB", (W, H), C_BG)
    d = ImageDraw.Draw(im)
    # faint grid
    for x in range(0, W, 60):
        d.line([x, 0, x, H], fill=(18, 17, 34))
    for y in range(0, H, 60):
        d.line([0, y, W, y], fill=(18, 17, 34))
    draw_label(d, f, label, game_title)
    # code panel
    lines = card["code"].strip("\n").split("\n")
    lh = 30
    px0, py0, px1 = 40, 200, 860
    py1 = max(py0 + 562, py0 + 64 + lh * len(lines) + 20)
    d.rounded_rectangle([px0, py0, px1, py1], 14, fill=C_PANEL, outline=(60, 52, 100), width=2)
    d.text((px0 + 22, py0 + 16), card["file"], font=f["code_b"], fill=C_ACC2)
    d.line([px0, py0 + 54, px1, py0 + 54], fill=(60, 52, 100), width=2)
    hl = set(card.get("hl", []))
    for i, ln in enumerate(lines):
        y = py0 + 70 + i * lh
        if i in hl:
            d.rectangle([px0 + 2, y - 3, px1 - 2, y + lh - 5], fill=C_HI)
            d.rectangle([px0 + 2, y - 3, px0 + 6, y + lh - 5], fill=C_ACC)
        x = px0 + 22
        for txt, col in tokens(ln):
            d.text((x, y), txt, font=f["code"], fill=col)
            x += d.textlength(txt, font=f["code"])
    # gameplay frame border (video goes in at 880,200 1000x562)
    d.rounded_rectangle([872, 192, 1888, 770], 10, outline=C_ACC, width=4)
    d.rounded_rectangle([866, 186, 1894, 776], 14, outline=(90, 30, 80), width=2)
    if card.get("note"):
        d.text((880, 790), card["note"], font=f["small"], fill=(160, 160, 200))
    im.save(path)


def label_png(path, label, game_title):
    f = fonts()
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    # bottom left: the HUD owns the top corners in both games
    tw = d.textlength(label, font=f["label"])
    y = 840
    d.rounded_rectangle([28, y - 12, 60 + tw, y + 64], 12, fill=(10, 8, 20, 170))
    d.text((44, y), label, font=f["label"], fill=(255, 255, 255))
    d.rectangle([44, y + 48, 44 + tw, y + 52], fill=C_ACC)
    im.save(path)


# ------------------------------------------------------------------ captions
def ass_time(t):
    t = max(0, t)
    h = int(t // 3600)
    m = int(t % 3600 // 60)
    s = t % 60
    return f"{h}:{m:02d}:{s:05.2f}"


def srt_time(t):
    ms = int(round(t * 1000))
    return f"{ms // 3600000:02d}:{ms // 60000 % 60:02d}:{ms // 1000 % 60:02d},{ms % 1000:03d}"


def write_subs(cues, ass_path, srt_path):
    head = f"""[Script Info]
ScriptType: v4.00+
PlayResX: {W}
PlayResY: {H}
WrapStyle: 0

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: Cap,Noto Sans,42,&H00FFFFFF,&H00FFFFFF,&H00140A14,&H96000000,-1,0,0,0,100,100,0,0,1,3.2,1.5,2,160,160,56,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
"""
    with open(ass_path, "w") as a, open(srt_path, "w") as s:
        a.write(head)
        for i, (t0, t1, text) in enumerate(cues):
            a.write(f"Dialogue: 0,{ass_time(t0)},{ass_time(t1)},Cap,,0,0,0,,{text}\n")
            s.write(f"{i + 1}\n{srt_time(t0)} --> {srt_time(t1)}\n{text}\n\n")


# ------------------------------------------------------------------ build
def build(game):
    sys.path.insert(0, HERE)
    import scripts
    S = scripts.GAMES[game]
    work = os.path.join(CACHE, game)
    os.makedirs(work, exist_ok=True)
    os.makedirs(OUT, exist_ok=True)
    src_video = S["footage"]
    total = probe_duration(src_video)
    shots, ends = load_shots(S["log"], total)

    # 1. voice lines and the timeline
    t = 0.0
    voice = np.zeros(int(SR * 60 * 12), dtype=np.float32)
    cues = []
    plan = []  # per section: start, dur, section
    for si, sec in enumerate(S["sections"]):
        start = t
        line_times = []
        if sec.get("fixed"):
            dur = sec["fixed"]
        else:
            lt = t + sec.get("lead", 0.35)
            for li, text in enumerate(sec["lines"]):
                a = tts(text)
                i0 = int(lt * SR)
                voice[i0:i0 + len(a)] += a
                d = len(a) / SR
                line_times.append(lt)
                cues.append((lt, lt + d + 0.15, text))
                lt += d + GAP_LINE
            dur = lt - GAP_LINE - t + GAP_SECTION
        plan.append((start, dur, sec, line_times))
        t += dur
    total_out = t
    voice = voice[: int(total_out * SR) + SR]
    vpath = os.path.join(work, "voice.wav")
    sf.write(vpath, voice, SR)
    print(f"{game}: {len(plan)} sections, {total_out:.1f} s")

    # 2. one clip per section (or per card)
    clips = []
    for si, (start, dur, sec, line_times) in enumerate(plan):
        label = sec.get("label", "")
        cards = sec.get("cards", [])
        # card switch points (by line index)
        pieces = []
        if cards:
            bounds = [0.0]
            for c in cards[1:]:
                bounds.append(line_times[c["at_line"]] - start - 0.1)
            bounds.append(dur)
            for ci, c in enumerate(cards):
                pieces.append((bounds[ci], bounds[ci + 1], c))
        else:
            pieces.append((0.0, dur, None))
        # footage: split section time over its shots
        shot_list = sec["shots"]
        seg_len = dur / len(shot_list)
        segs = []
        for k, (name, off) in enumerate(shot_list):
            s0 = shots[name] + off
            s0 = max(shots[name], min(s0, ends[name] - seg_len)) if ends[name] - shots[name] > seg_len else shots[name]
            segs.append((k * seg_len, (k + 1) * seg_len, s0))
        for pi, (p0, p1, card) in enumerate(pieces):
            out = os.path.join(work, f"s{si:02d}_{pi}.mp4")
            plen = p1 - p0
            # the footage pieces that fall in [p0,p1)
            parts = []
            for a0, a1, s0 in segs:
                lo, hi = max(a0, p0), min(a1, p1)
                if hi - lo > 0.02:
                    parts.append((s0 + (lo - a0), hi - lo))
            inputs = []
            fl = []
            for k, (ss, ll) in enumerate(parts):
                inputs += ["-ss", f"{ss:.3f}", "-t", f"{ll:.3f}", "-i", src_video]
                fl.append(f"[{k}:v]setpts=PTS-STARTPTS,fps={FPS},scale={W}:{H}[v{k}];[{k}:a]asetpts=PTS-STARTPTS,aresample={SR}[a{k}]")
            n = len(parts)
            cat = "".join(f"[v{k}][a{k}]" for k in range(n)) + f"concat=n={n}:v=1:a=1[gv][ga]"
            gvol = GAME_VOL_CARD if sec.get("fixed") else GAME_VOL_UNDER_VOICE
            gvol = sec.get("game_vol", gvol)
            fl.append(cat)
            fl.append(f"[ga]volume={gvol},apad,atrim=0:{plen:.3f}[ao]")
            if card:
                png = os.path.join(work, f"card{si:02d}_{pi}.png")
                card_png(png, label, S["title"], card)
                inputs += ["-loop", "1", "-i", png]
                fl.append(f"[gv]scale=1000:562[sm];[{n}:v][sm]overlay=880:200:shortest=1,trim=0:{plen:.3f}[vo]")
            elif label:
                png = os.path.join(work, f"label{si:02d}.png")
                label_png(png, label, S["title"])
                inputs += ["-loop", "1", "-i", png]
                fl.append(f"[gv][{n}:v]overlay=0:0:shortest=1,trim=0:{plen:.3f}[vo]")
            else:
                fl.append(f"[gv]trim=0:{plen:.3f}[vo]")
            fl[-1] = fl[-1].replace("[vo]", ",setpts=PTS-STARTPTS,tpad=stop_mode=clone:stop_duration=1,trim=0:%.3f[vo]" % plen)
            cmd = ["ffmpeg", "-y", "-v", "error"] + inputs + ["-filter_complex", ";".join(fl), "-map", "[vo]", "-map", "[ao]",
                   "-c:v", "libx264", "-preset", "fast", "-crf", "16", "-pix_fmt", "yuv420p", "-r", str(FPS),
                   "-c:a", "pcm_s16le", "-ar", str(SR), "-ac", "2", "-t", f"{plen:.3f}", out.replace(".mp4", ".mkv")]
            run(cmd)
            clips.append(out.replace(".mp4", ".mkv"))
        print(f"  section {si} {label or '(no label)'}: {dur:.1f} s")

    # 3. concat, add voice, burn captions, normalise loudness
    lst = os.path.join(work, "clips.txt")
    with open(lst, "w") as f:
        for c in clips:
            f.write(f"file '{c}'\n")
    joined = os.path.join(work, "joined.mkv")
    run(["ffmpeg", "-y", "-v", "error", "-f", "concat", "-safe", "0", "-i", lst, "-c", "copy", joined])
    ass = os.path.join(work, "subs.ass")
    final = os.path.join(OUT, S["out"])
    srt = final[:-4] + ".srt"
    write_subs(cues, ass, srt)
    fc = (f"[0:a][1:a]amix=inputs=2:duration=first:normalize=0,loudnorm=I=-14:TP=-1.5:LRA=11,aresample={SR}[a];"
          f"[0:v]subtitles='{ass}'[v]")
    run(["ffmpeg", "-y", "-v", "error", "-i", joined, "-i", vpath, "-filter_complex", fc, "-map", "[v]", "-map", "[a]",
         "-c:v", "libx264", "-preset", "slow", "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
         "-c:a", "aac", "-b:a", "192k", "-t", f"{total_out:.3f}", final])
    print("wrote", final, f"{probe_duration(final):.1f} s")


if __name__ == "__main__":
    build(sys.argv[1] if len(sys.argv) > 1 else "street")
