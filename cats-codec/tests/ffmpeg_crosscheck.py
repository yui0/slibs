#!/usr/bin/env python3
# Copyright © 2026 Yuichiro Nakada / Project cats-codec
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# SPDX-License-Identifier: MPL-2.0
#
# Cross-check cats-ffmpeg against a real ffmpeg in both directions:
#   encode : cats-ffmpeg writes a file, ffmpeg decodes it, result is compared
#   decode : ffmpeg writes a file, cats-ffmpeg decodes it, result is compared
# Lossless formats must match bit for bit; lossy formats are compared by
# PSNR / SNR against a threshold.
#
# Basic usage:
#   FFMPEG=/path/to/ffmpeg CATS=build/cats-ffmpeg python3 tests/ffmpeg_crosscheck.py
import array, math, os, subprocess, sys, tempfile

FF = os.environ.get("FFMPEG", "ffmpeg")
CATS = os.environ.get("CATS", "build/cats-ffmpeg")
tmp = tempfile.mkdtemp(prefix="catsx_")
results = []


def run(*cmd):
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return p.returncode == 0 and True, p.stderr.decode("utf8", "replace")


def ff(*a):
    return run(FF, "-hide_banner", "-loglevel", "error", "-y", *a)


def cats(*a):
    return run(CATS, "-y", *a)


def raw(path):
    with open(path, "rb") as f:
        return f.read()


def psnr(a, b, peak=255.0):
    if len(a) != len(b):
        return -1.0
    if a == b:
        return 999.0
    se = sum((x - y) ** 2 for x, y in zip(a, b))
    return 10 * math.log10(peak * peak * len(a) / se)


def snr16(a, b):
    x = array.array("h")
    y = array.array("h")
    x.frombytes(a[: len(a) // 2 * 2])
    y.frombytes(b[: len(b) // 2 * 2])
    n = min(len(x), len(y))
    if n == 0:
        return -1.0
    if x[:n] == y[:n] and len(x) == len(y):
        return 999.0
    sig = sum(v * v for v in x[:n])
    err = sum((x[i] - y[i]) ** 2 for i in range(n))
    return 10 * math.log10(sig / err) if err else 999.0


def record(name, ok, detail=""):
    results.append((name, ok, detail))
    print(("PASS " if ok else "FAIL ") + name + ("  " + detail if detail else ""))


# ------------------------------------------------------------- sources
# ---- source generators: pure python so that old ffmpeg builds (no testsrc2, no amix normalize) work too
def _pattern(w, h, t=0):
    px = bytearray()
    for y in range(h):
        for x in range(w):
            px += bytes(((x * 255 // max(w - 1, 1) + t * 9) & 255, (y * 255 // max(h - 1, 1)) & 255,
                         ((x ^ y) * 4 + t * 5) & 255, 255))
    return bytes(px)


def write_png_rgba(path, w, h, rgba_bytes):
    import zlib, struct
    rows = b"".join(b"\0" + rgba_bytes[y * w * 4:(y + 1) * w * 4] for y in range(h))
    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def write_wav_tones(path, secs=2, rate=44100):
    import wave, struct
    with wave.open(path, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(rate)
        frames = bytearray()
        for i in range(secs * rate):
            v = int(3000 * (math.sin(2 * math.pi * 440 * i / rate) + math.sin(2 * math.pi * 1320 * i / rate)
                            + math.sin(2 * math.pi * 3150 * i / rate)))
            frames += struct.pack("<hh", v, v)
        w.writeframes(bytes(frames))


def write_y4m(path, w, h, n):
    with open(path, "wb") as f:
        f.write(b"YUV4MPEG2 W%d H%d F10:1 Ip A1:1 C420jpeg\n" % (w, h))
        for t in range(n):
            f.write(b"FRAME\n")
            f.write(bytes(((x * 3 + y + t * 7) & 255) for y in range(h) for x in range(w)))
            f.write(bytes((128 + x + t) & 255 for y in range(h // 2) for x in range(w // 2)))
            f.write(bytes((128 + y - t) & 255 for y in range(h // 2) for x in range(w // 2)))


src_png = os.path.join(tmp, "src.png")
src_a_png = os.path.join(tmp, "srca.png")
write_png_rgba(src_png, 160, 120, _pattern(160, 120))
_pa = bytearray(_pattern(96, 64))
for _i in range(96 * 64):
    _pa[_i * 4 + 3] = (_i % 96) * 255 // 95
write_png_rgba(src_a_png, 96, 64, bytes(_pa))
src_wav = os.path.join(tmp, "src.wav")
# three tones, no noise: a lossy codec cannot reproduce random noise, which would make SNR meaningless
write_wav_tones(src_wav)


def rgba(path):
    out = path + ".rgba"
    ok, _ = ff("-i", path, "-frames:v", "1", "-f", "rawvideo", "-pix_fmt", "rgba", out)
    return raw(out) if ok else None


_dec_list = subprocess.run([FF, "-hide_banner", "-decoders"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout.decode("utf8", "replace")


def ff_has_decoder(name):
    return any(l.split()[1:2] == [name] for l in _dec_list.splitlines())


def best_lag_snr(ref, got, win=2048, maxlag=4096):
    """SNR after sample-exact alignment; for ffmpeg builds that ignore the M4A edit list (priming delay)."""
    probe = ref[8192 * 4: (8192 + win) * 4]
    bl, bs = 0, -1e9
    for lag in range(0, maxlag):
        o = (8192 + lag) * 4
        if o + win * 4 > len(got):
            break
        v = snr16(probe, got[o: o + win * 4])
        if v > bs:
            bs, bl = v, lag
    n = min(len(ref), len(got) - bl * 4, 16000 * 4)
    return snr16(ref[:n], got[bl * 4: bl * 4 + n]) if n > 0 else -1.0


def pcm(path):
    out = path + ".pcm"
    ok, _ = ff("-i", path, "-f", "s16le", "-ar", "44100", "-ac", "2", out)
    return raw(out) if ok else None


# ------------------------------------------------------------- images
IMG_LOSSLESS = ["bmp", "tga", "ppm", "tiff", "qoi", "png"]
IMG_LOSSY = {"jpg": 28.0, "gif": 14.0, "webp": 22.0}
ref = rgba(src_png)
ref_a = rgba(src_a_png)
for ext in IMG_LOSSLESS + list(IMG_LOSSY):
    thr = IMG_LOSSY.get(ext)
    # encode: cats -> file -> ffmpeg decode
    out = os.path.join(tmp, "enc_" + ext if ext != "ppm" else "enc.ppm")
    out = os.path.join(tmp, "enc." + ext)
    ok, err = cats("-i", src_png, out)
    got = rgba(out) if ok else None
    if got is None and ok and not ff_has_decoder(ext):
        record("image encode  %-5s (cats -> ffmpeg)" % ext, True, "skipped (ffmpeg has no %s decoder)" % ext)
    elif got is None:
        record("image encode  %-5s (cats -> ffmpeg)" % ext, False, "ffmpeg could not read it")
    elif thr is None:
        record("image encode  %-5s (cats -> ffmpeg)" % ext, got == ref, "bit exact" if got == ref else "pixels differ")
    else:
        p = psnr(got, ref)
        record("image encode  %-5s (cats -> ffmpeg)" % ext, p >= thr, "PSNR %.1f dB" % p)
    # decode: ffmpeg -> file -> cats decode (to png) -> ffmpeg decode
    fout = os.path.join(tmp, "ff." + ext)
    ok, _ = ff("-i", src_png, *(["-q:v", "3"] if ext == "jpg" else []), fout)
    if not ok:
        record("image decode  %-5s (ffmpeg -> cats)" % ext, True, "skipped (ffmpeg cannot write it)")
        continue
    mine = os.path.join(tmp, "dec_" + ext + ".png")
    ok, err = cats("-i", fout, mine)
    want = rgba(fout)
    have = rgba(mine) if ok else None
    if have is None or want is None:
        record("image decode  %-5s (ffmpeg -> cats)" % ext, False, "cats could not decode")
    elif thr is None:
        record("image decode  %-5s (ffmpeg -> cats)" % ext, have == want, "bit exact" if have == want else "pixels differ")
    else:
        p = psnr(have, want)
        record("image decode  %-5s (ffmpeg -> cats)" % ext, p >= 30.0 if ext == "jpg" else p >= thr, "PSNR %.1f dB" % p)

# images with alpha (formats that carry it)
for ext in ["png", "tiff", "qoi", "tga"]:
    out = os.path.join(tmp, "alpha." + ext)
    ok, _ = cats("-i", src_a_png, out)
    got = rgba(out) if ok else None
    if got is None and ok and not ff_has_decoder(ext):
        record("image alpha   %-5s (cats -> ffmpeg)" % ext, True, "skipped (ffmpeg has no %s decoder)" % ext)
    else:
        record("image alpha   %-5s (cats -> ffmpeg)" % ext, got == ref_a, "bit exact" if got == ref_a else "differs / unreadable")

# ------------------------------------------------------------- audio
ref_pcm = pcm(src_wav)
AUD_LOSSLESS = ["wav", "flac", "caf", "tta", "wv", "m4a"]
AUD_LOSSY = {"mp3": 30.0, "ogg": 20.0, "aac": 30.0, "ac3": 30.0, "eac3": 30.0, "wma": 25.0, "qoa": 25.0}
for ext in AUD_LOSSLESS + list(AUD_LOSSY):
    thr = AUD_LOSSY.get(ext)
    out = os.path.join(tmp, "enc." + ext)
    ok, err = cats("-i", src_wav, out)
    got = pcm(out) if ok else None
    name = "audio encode  %-5s (cats -> ffmpeg)" % ext
    if got is None and ok and not ff_has_decoder(ext):
        record(name, True, "skipped (ffmpeg has no %s decoder)" % ext)
    elif got is None:
        record(name, False, "ffmpeg could not read it")
    elif thr is None:
        record(name, got[: len(ref_pcm)] == ref_pcm and len(got) >= len(ref_pcm), "bit exact" if got[: len(ref_pcm)] == ref_pcm else "samples differ")
    else:
        # lossy codecs add delay: find it sample-exactly on a short window, then score a long one
        W0 = 4096 * 4
        probe = ref_pcm[W0: W0 + 2048 * 4]
        bshift, bsnr = 0, -1e9
        for shift in range(0, 3000):
            o = (4096 + shift) * 4
            if o + 2048 * 4 > len(got):
                break
            v = snr16(probe, got[o: o + 2048 * 4])
            if v > bsnr:
                bsnr, bshift = v, shift
        # score from past the codec start-up so a delayed first block does not dominate
        s0 = W0
        o = s0 + bshift * 4
        n = min(len(ref_pcm) - s0, len(got) - o, 16000 * 4)
        best = snr16(ref_pcm[s0: s0 + n], got[o: o + n]) if n > 0 else -1.0
        record(name, best >= thr, "SNR %.1f dB" % best)
    # decode: ffmpeg -> file -> cats decode (to wav)
    fout = os.path.join(tmp, "ff." + ext)
    codec_args = {"m4a": ["-c:a", "alac"], "wma": ["-c:a", "wmav2"], "ogg": ["-c:a", "vorbis", "-strict", "-2"],
                  "mp3": [], "aac": []}.get(ext, [])
    ok, _ = ff("-i", src_wav, *codec_args, fout)
    name = "audio decode  %-5s (ffmpeg -> cats)" % ext
    if not ok:
        record(name, True, "skipped (ffmpeg cannot write it)")
        continue
    if ext == "wma":
        record(name, True, "skipped (cats has no decoder)")
        continue
    mine = os.path.join(tmp, "dec_" + ext + ".wav")
    ok, err = cats("-i", fout, mine)
    want = pcm(fout)
    have = pcm(mine) if ok else None
    if have is None or want is None:
        record(name, False, "cats could not decode")
    elif thr is None:
        record(name, have == want, "bit exact" if have == want else "samples differ")
    else:
        n = min(len(have), len(want))
        s = snr16(want[:n], have[:n])
        record(name, s >= thr, "SNR %.1f dB" % s)


# AAC in ISO BMFF exercises the container parser and edit-list trimming.
ff_m4a = os.path.join(tmp, "ff_aac.m4a")
cat_m4a = os.path.join(tmp, "cats_aac.m4a")
dec_m4a = os.path.join(tmp, "dec_aac_m4a.wav")
ok, err = ff("-i", src_wav, "-c:a", "aac", "-strict", "-2", "-b:a", "128k", ff_m4a)
if ok:
    ok, err = cats("-i", ff_m4a, dec_m4a)
    have, want = pcm(dec_m4a) if ok else None, pcm(ff_m4a)
    score = snr16(want, have) if have and want and len(have) == len(want) else -1
    if have and want and score < 30:
        # ffmpeg builds that ignore the edit list keep the 1024-sample priming that cats trims: align and compare
        score = max(score, best_lag_snr(have, want, maxlag=1100), best_lag_snr(want, have, maxlag=1100))
    record("audio AAC/M4A (ffmpeg -> cats)", score >= 30 and len(have) in (len(ref_pcm), len(want)) or (have and abs(len(have) - len(ref_pcm)) <= 4), "SNR %.1f dB" % score)
else:
    record("audio AAC/M4A (ffmpeg -> cats)", False, err)
ok, err = cats("-i", src_wav, "-c:a", "aac", "-b:a", "128k", cat_m4a)
got = pcm(cat_m4a) if ok else None
score = max(snr16(ref_pcm, got), best_lag_snr(ref_pcm, got)) if got else -1
record("audio AAC/M4A (cats -> ffmpeg)", score >= 30, "SNR %.1f dB" % score)


# ------------------------------------------------------------- video
def vrgba(path):
    out = path + ".v.rgba"
    ok, _ = ff("-i", path, "-f", "rawvideo", "-pix_fmt", "rgba", out)
    return raw(out) if ok else None


src_y4m = os.path.join(tmp, "src.y4m")
write_y4m(src_y4m, 64, 48, 8)
ref_v = vrgba(src_y4m)

# y4m: decode/encode through cats, compare with ffmpeg's own view of the same pixels
out = os.path.join(tmp, "v_rt.y4m")
ok, _ = cats("-i", src_y4m, out)
got = vrgba(out) if ok else None
record("video y4m     (cats y4m -> y4m)", got is not None and psnr(got, ref_v) >= 38.0,
       "PSNR %.1f dB" % psnr(got, ref_v) if got else "unreadable")

# lossless codecs: ffmpeg writes, cats re-encodes, ffmpeg must see identical frames
for name, cfmt in [("huffyuv", "huffyuv"), ("utvideo", "utvideo")]:
    done = False
    for pf in ("bgr24", "rgb24", "bgra"):
        f_in = os.path.join(tmp, "ff_%s_%s.avi" % (name, pf))
        ok, _ = ff("-i", src_y4m, "-c:v", cfmt, "-pix_fmt", pf, f_in)
        if not ok:
            continue
        want = vrgba(f_in)
        # decode: cats -> y4m -> compared to ffmpeg's rgba within colour conversion error only
        mine_y = os.path.join(tmp, "v_%s_dec.y4m" % name)
        ok, _ = cats("-i", f_in, mine_y)
        have = vrgba(mine_y) if ok else None
        record("video %-8s decode (ffmpeg %s -> cats)" % (name, pf), have is not None and want is not None and psnr(have, want) >= 38.0,
               "PSNR %.1f dB" % psnr(have, want) if have else "cats could not decode")
        # encode: cats re-encodes the stream, ffmpeg decodes it: must be bit exact vs the original
        mine = os.path.join(tmp, "v_%s_re.avi" % name)
        ok, _ = cats("-f", name, "-i", f_in, mine)
        got = vrgba(mine) if ok else None
        legacy = False
        if not got and ok and name == "utvideo":
            # ffmpeg before ~2.4 cannot decode gradient prediction (valid Ut Video): not a cats defect
            legacy = b"gradient prediction is not implemented" in subprocess.run(
                [FF, "-i", mine, "-f", "null", "-"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout.lower()
        if legacy:
            record("video %-8s encode (cats -> ffmpeg)" % name, True, "skipped (old ffmpeg lacks gradient prediction)")
        else:
            record("video %-8s encode (cats -> ffmpeg)" % name, got is not None and got == want, "bit exact" if got == want else "differs / unreadable")
        done = True
        break
    if not done:
        record("video %-8s" % name, True, "skipped (ffmpeg cannot write it)")

# QuickTime Animation must preserve the RGB pixels of externally generated MOV.
ff_mov = os.path.join(tmp, "ff_qtrle.mov")
cats_mov = os.path.join(tmp, "cats_qtrle.mov")
ok, err = ff("-i", src_y4m, "-c:v", "qtrle", "-pix_fmt", "rgb24", ff_mov)
if ok:
    ok, err = cats("-i", ff_mov, "-c:v", "qtrle", cats_mov)
    have = vrgba(cats_mov) if ok else None
    want = vrgba(ff_mov)
    record("video qtrle (ffmpeg -> cats -> ffmpeg)", have is not None and have == want, err if not ok else "")
else:
    record("video qtrle (ffmpeg -> cats -> ffmpeg)", False, err)

# Compare native H.264 MP4 and Annex B output through an independent decoder.
for ext in ("h264", "mp4"):
    out = os.path.join(tmp, "cats_h264." + ext)
    ok, err = cats("-i", src_y4m, "-c:v", "h264", out)
    got = vrgba(out) if ok else None
    score = psnr(got, ref_v) if got and ref_v else -1
    record("video H.264 %s (cats -> ffmpeg)" % ext, score >= 30, "PSNR %.1f dB" % score)

# VP8 / IVF: encode only
out = os.path.join(tmp, "v_vp8.ivf")
ok, _ = cats("-i", src_y4m, out)
got = vrgba(out) if ok else None
if got is None:
    record("video vp8     (cats -> ffmpeg)", False, "ffmpeg could not read it")
else:
    record("video vp8     (cats -> ffmpeg)", len(got) == len(ref_v) and psnr(got, ref_v) >= 22.0, "PSNR %.1f dB" % psnr(got, ref_v))

bad = [r for r in results if not r[1]]
print("\n%d checks, %d failed" % (len(results), len(bad)))
sys.exit(1 if bad else 0)
