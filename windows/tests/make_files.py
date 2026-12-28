"""Creates small test songs: python3 make_files.py OUTPUT_FOLDER"""
import io, os, sys, subprocess, numpy as np
from mutagen.flac import FLAC, Picture
from mutagen.id3 import ID3, APIC, TIT2, TPE1, TALB, TRCK
from mutagen.wave import WAVE
from PIL import Image

out = sys.argv[1]
music, work = f"{out}/music", f"{out}/work"
for folder in (f"{music}/Gapless", f"{music}/Ünïcode ☂", f"{music}/Plain", work):
    os.makedirs(folder, exist_ok=True)

def cover(color, kind="JPEG"):
    image = Image.new("RGB", (700, 700), color)
    image.paste((20, 20, 20), (200, 200, 500, 500))
    data = io.BytesIO(); image.save(data, kind); return data.getvalue()

def encode(path, rate, raw, args):
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "s32le", "-ar", str(rate), "-ac", "2", "-i", "-", *args, path], input=raw, check=True)

def noise(seed, frames):
    values = np.random.default_rng(seed).integers(-2**22, 2**22, frames * 2, dtype=np.int32)
    return (values << 8).astype("<i4").tobytes()

expected = b""
for number in (1, 2):
    raw = noise(number, 96000 + 123 * number)
    path = f"{music}/Gapless/{number}.flac"
    encode(path, 96000, raw, ["-c:a", "flac", "-sample_fmt", "s32", "-bits_per_raw_sample", "24"])
    song = FLAC(path)
    song.update(title=f"Part {number}", artist="Tester", album="Gapless", tracknumber=str(number))
    picture = Picture(); picture.type = 3; picture.mime = "image/jpeg"; picture.data = cover((217, 119, 87)); song.add_picture(picture)
    song.save()
    # 24-bit device layout: the top three bytes of every sample
    expected += np.frombuffer(raw, np.uint8).reshape(-1, 4)[:, 1:].tobytes()
open(f"{work}/expected.raw", "wb").write(expected)

for name, extension in (("Über alles", "mp3"), ("Şarkı ☂", "wav")):
    path = f"{music}/Ünïcode ☂/{name}.{extension}"
    encode(path, 44100, noise(5, 44100 * 3), [])
    song = WAVE(path) if extension == "wav" else None
    tags = ID3()
    for frame in (TIT2(encoding=1, text=name), TPE1(encoding=3, text="Björk Test"), TALB(encoding=1, text="Ünïcode Album"),
                  TRCK(encoding=0, text="1" if extension == "mp3" else "2"),
                  APIC(encoding=3, mime="image/png", type=3, data=cover((95, 107, 87), "PNG"))):
        tags.add(frame)
    if extension == "wav":
        song.add_tags()
        for frame in tags.values(): song.tags.add(frame)
        song.save()
    else:
        tags.save(path)

for number in (1, 2, 3):
    encode(f"{music}/Plain/0{number} - Song {number}.wav", 44100, noise(9 + number, 44100 * 4), ["-c:a", "pcm_s16le"])
open(f"{music}/Plain/cover.jpg", "wb").write(cover((215, 25, 33)))
open(f"{music}/Plain/._junk.wav", "wb").write(b"junk")
if not os.path.exists(f"{music}/link"):
    os.symlink(f"{music}/Plain", f"{music}/link")
