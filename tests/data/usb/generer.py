#!/usr/bin/env python3
"""Produit les fichiers audio de test du lecteur USB.

Le programme n'ayant aucun encodeur, ces fichiers sont versionnés. Ils ne sont à
refaire que si ce script change. Il faut l'outil « ffmpeg » complet (avec
libmp3lame, libopus et libvorbis) :

    FFMPEG=/chemin/ffmpeg python3 tests/data/usb/generer.py

Versions utilisées : voir VERSIONS.txt, écrit par ce script.
"""
import os
import random
import struct
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
FFMPEG = os.environ.get("FFMPEG", "ffmpeg")
# Les pistes Ogg Vorbis sont produites par « oggenc » (vorbis-tools),
# l'encodeur de référence
OGGENC = os.environ.get("OGGENC", "oggenc")

# Sinus continu de 997 Hz à -12 dBFS, coupé en trois pistes
TONE_HZ = 997
AMPLITUDE = 0.25
PARTS = 3
PART_SAMPLES = {44100: 30870, 48000: 33600}   # 0,7 s


def ffmpeg(*arguments):
    subprocess.check_call([FFMPEG, "-hide_banner", "-loglevel", "error", "-y",
                           *arguments])


def path(name):
    return os.path.join(HERE, name)


def source(expressions, rate, samples, layout=None):
    """Signal calculé, au nombre exact d'échantillons."""
    graph = "aevalsrc=exprs='%s':s=%d" % (expressions, rate)
    if layout:
        graph += ":c=%s" % layout
    graph += ",atrim=end_sample=%d" % samples
    return ["-f", "lavfi", "-i", graph]


def encode(name, signal, *options):
    ffmpeg(*signal, "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact",
           *options, path(name))


FORMATS = [
    ("mp3", 44100, ["-c:a", "libmp3lame", "-b:a", "192k"]),
    ("aac.m4a", 44100, ["-c:a", "aac", "-b:a", "192k"]),
    ("alac.m4a", 44100, ["-c:a", "alac", "-sample_fmt", "s16p"]),
    ("flac", 44100, ["-c:a", "flac", "-sample_fmt", "s16"]),
    ("opus", 48000, ["-c:a", "libopus", "-b:a", "160k"]),
    ("ogg", 44100, None),
    ("wav", 44100, ["-c:a", "pcm_s16le"]),
    ("aiff", 44100, ["-c:a", "pcm_s16be"]),
    ("wv", 44100, ["-c:a", "wavpack", "-sample_fmt", "s16p"]),
]


def gapless():
    for extension, rate, options in FORMATS:
        length = PART_SAMPLES[rate]
        for part in range(PARTS):
            tone = "%g*sin(2*PI*%d*(n+%d)/%d)" % (AMPLITUDE, TONE_HZ, part * length, rate)
            name = "sinus%d.%s" % (part + 1, extension)
            if options is None:
                encode("temporaire.wav", source(tone + "|" + tone, rate, length),
                       "-c:a", "pcm_s16le")
                subprocess.check_call([OGGENC, "--quiet", "-q", "6", "--serial",
                                       str(part + 1), "--discard-comments",
                                       "-o", path(name), path("temporaire.wav")])
                os.remove(path("temporaire.wav"))
            else:
                encode(name, source(tone + "|" + tone, rate, length), *options)


def formats():
    def tone(rate, seconds, hz=TONE_HZ):
        return "%g*sin(2*PI*%d*n/%d)" % (AMPLITUDE, hz, rate), rate, int(rate * seconds)

    expression, rate, samples = tone(192000, 0.25)
    encode("hd.flac", source(expression + "|" + expression, rate, samples),
           "-c:a", "flac", "-sample_fmt", "s32", "-bits_per_raw_sample", "24")
    expression, rate, samples = tone(96000, 0.25)
    encode("pcm24.wav", source(expression + "|" + expression, rate, samples),
           "-c:a", "pcm_s24le")
    expression, rate, samples = tone(44100, 0.4)
    encode("mono.flac", source(expression, rate, samples), "-c:a", "flac",
           "-sample_fmt", "s16")
    # 5.1 : seul le canal central porte le son
    silent_center = "0|0|%s|0|0|0" % expression
    encode("multicanal.flac", source(silent_center, rate, samples, "5.1"),
           "-c:a", "flac", "-sample_fmt", "s16")
    encode("brut.aac", source(expression + "|" + expression, rate, samples),
           "-c:a", "aac", "-b:a", "128k", "-f", "adts")


def seek():
    """Douze secondes dont la fréquence change à chaque seconde."""
    steps = "%g*sin(2*PI*(300+100*floor(n/44100))*n/44100)" % AMPLITUDE
    signal = source(steps, 44100, 44100 * 12)
    encode("paliers_vbr.mp3", signal, "-c:a", "libmp3lame", "-q:a", "5")
    encode("paliers.m4a", signal, "-c:a", "aac", "-b:a", "64k")
    encode("paliers.flac", signal, "-c:a", "flac", "-sample_fmt", "s16",
           "-compression_level", "12")
    opus = "%g*sin(2*PI*(300+100*floor(n/48000))*n/48000)" % AMPLITUDE
    encode("paliers.opus", source(opus, 48000, 48000 * 12), "-c:a", "libopus",
           "-b:a", "48k")


def seek_vorbis():
    steps = "%g*sin(2*PI*(300+100*floor(n/44100))*n/44100)" % AMPLITUDE
    encode("temporaire.wav", source(steps, 44100, 44100 * 12), "-c:a", "pcm_s16le")
    subprocess.check_call([OGGENC, "--quiet", "-q", "3", "--serial", "9",
                           "--discard-comments", "-o", path("paliers.ogg"),
                           path("temporaire.wav")])
    os.remove(path("temporaire.wav"))


def replay_gain():
    tone = "%g*sin(2*PI*%d*n/44100)" % (AMPLITUDE, TONE_HZ)
    signal = source(tone + "|" + tone, 44100, 17640)
    tags = ["-metadata", "REPLAYGAIN_TRACK_GAIN=-6.50 dB",
            "-metadata", "REPLAYGAIN_TRACK_PEAK=0.250000",
            "-metadata", "REPLAYGAIN_ALBUM_GAIN=+20.00 dB",
            "-metadata", "REPLAYGAIN_ALBUM_PEAK=0.500000"]
    encode("rg.flac", signal, "-c:a", "flac", "-sample_fmt", "s16", *tags)
    encode("rg.mp3", signal, "-c:a", "libmp3lame", "-b:a", "192k", *tags)
    opus = "%g*sin(2*PI*%d*n/48000)" % (AMPLITUDE, TONE_HZ)
    encode("rg.opus", source(opus + "|" + opus, 48000, 19200), "-c:a", "libopus",
           "-b:a", "160k", "-metadata", "R128_TRACK_GAIN=-2816",
           "-metadata", "R128_ALBUM_GAIN=-1280")


# ---------------------------------------------------------------- iTunSMPB
def atoms(data, start, end):
    """(position, taille, type) des atomes d'une zone."""
    at = start
    while at + 8 <= end:
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        if size < 8:
            break
        yield at, size, kind
        at += size


def find(data, start, end, kind):
    for at, size, found in atoms(data, start, end):
        if found == kind:
            return at, size
    raise SystemExit("atome absent : %r" % kind)


def box(kind, payload):
    return struct.pack(">I4s", len(payload) + 8, kind) + payload


def itunes_gapless(source_name, target_name, priming, count):
    """Variante à la façon d'iTunes : sans liste de montage, avec l'étiquette
    iTunSMPB. « moov » étant à la fin du fichier, les positions du son ne
    changent pas."""
    data = bytearray(open(path(source_name), "rb").read())
    moov, moov_size = find(data, 0, len(data), b"moov")
    if moov + moov_size != len(data):
        raise SystemExit("moov n'est pas à la fin")
    total = (priming + count + 1023) // 1024 * 1024
    value = " 00000000 %08X %08X %016X%s" % (
        priming, total - priming - count, count, " 00000000" * 8)
    free = box(b"----",
               box(b"mean", b"\0\0\0\0com.apple.iTunes") +
               box(b"name", b"\0\0\0\0iTunSMPB") +
               box(b"data", b"\0\0\0\1\0\0\0\0" + value.encode("ascii")))
    body = bytearray(data[moov + 8:])
    # Liste de montage neutralisée
    at = body.find(b"edts")
    if at >= 0:
        body[at:at + 4] = b"free"
    udta, udta_size = find(body, 0, len(body), b"udta")
    meta, meta_size = find(body, udta + 8, udta + udta_size, b"meta")
    ilst, ilst_size = find(body, meta + 12, meta + meta_size, b"ilst")
    body[ilst + ilst_size:ilst + ilst_size] = free
    for position in (udta, meta, ilst):
        size = struct.unpack(">I", body[position:position + 4])[0]
        body[position:position + 4] = struct.pack(">I", size + len(free))
    open(path(target_name), "wb").write(data[:moov] + box(b"moov", bytes(body)))


def itunes():
    for part in range(PARTS):
        length = PART_SAMPLES[44100]
        tone = "%g*sin(2*PI*%d*(n+%d)/44100)" % (AMPLITUDE, TONE_HZ, part * length)
        # « -metadata » : crée les atomes udta, meta et ilst à compléter
        ffmpeg(*source(tone + "|" + tone, 44100, length), "-c:a", "aac", "-b:a", "192k",
               "-fflags", "+bitexact", "-flags:a", "+bitexact", "-metadata", "title=Sinus",
               path("temporaire.m4a"))
        # L'encodeur AAC de FFmpeg ajoute 1024 échantillons d'amorçage
        itunes_gapless("temporaire.m4a", "itunes%d.m4a" % (part + 1), 1024, length)
    os.remove(path("temporaire.m4a"))


def invalid():
    noise = random.Random(7)
    with open(path("corrompu.mp3"), "wb") as out:
        out.write(bytes(noise.randrange(256) for _ in range(4096)))
    with open(path("corrompu.flac"), "wb") as out:
        out.write(b"fLaC" + bytes(noise.randrange(256) for _ in range(2048)))
    ffmpeg("-f", "lavfi", "-i", "color=c=black:s=32x32:d=0.2:r=10", "-c:v", "mpeg4",
           "-fflags", "+bitexact", path("sans_audio.mp4"))
    # Liste de lecture déguisée en MP3 : elle ne doit rien faire lire ailleurs
    with open(path("liste.mp3"), "w", newline="\n") as out:
        out.write("#EXTM3U\n#EXT-X-TARGETDURATION:1\n#EXTINF:1,\n"
                  "http://127.0.0.1:9/son.aac\n#EXT-X-ENDLIST\n")


if __name__ == "__main__":
    gapless()
    formats()
    seek()
    seek_vorbis()
    replay_gain()
    itunes()
    invalid()
    version = subprocess.check_output([FFMPEG, "-hide_banner", "-version"], text=True)
    with open(path("VERSIONS.txt"), "w", newline="\n") as out:
        out.write("Fichiers produits par generer.py avec :\n")
        out.write("".join(line + "\n" for line in version.splitlines()
                          if line.startswith(("ffmpeg ", "libav", "libsw"))))
        out.write(subprocess.check_output([OGGENC, "--version"], text=True))
