# PlatformIO extra script (update 24, update 39): writes the speech models into the "model"
# partition of partitions_voice.csv on every upload. Without them voice commands can't start.
# The models come with the Arduino core (srmodels.bin: wake word "Hi ESP" + English commands +
# voice activity). Update 39: if voice_models/ holds a wake word model (a "wn..." folder, e.g.
# wn9_heyivy_tts2 = "Hey Ivy"), the core's wake word is swapped for it — the rest stays as is.
# Must run as "pre:" — the upload command is put together before "post:" scripts run.
import csv
import os
import struct

Import("env")  # noqa: F821  (provided by PlatformIO)

platform = env.PioPlatform()  # noqa: F821
libs = platform.get_package_dir("framework-arduinoespressif32-libs")
core_models = os.path.join(libs, "esp32s3", "esp_sr", "srmodels.bin")
project = env.subst("$PROJECT_DIR")  # noqa: F821
own_dir = os.path.join(project, "voice_models")


def unpack(blob):
    """srmodels.bin → [(model name, [(file name, bytes), ...]), ...] (ESP-SR pack_model.py format)."""
    (count,) = struct.unpack_from("<I", blob, 0)
    off = 4
    models = []
    for _ in range(count):
        name = blob[off:off + 32].split(b"\0")[0].decode()
        (files,) = struct.unpack_from("<I", blob, off + 32)
        off += 36
        entries = []
        for _ in range(files):
            fname = blob[off:off + 32].split(b"\0")[0].decode()
            start, length = struct.unpack_from("<II", blob, off + 32)
            off += 40
            entries.append((fname, blob[start:start + length]))
        models.append((name, entries))
    return models


def pack(models):
    file_count = sum(len(files) for _, files in models)
    header_len = 4 + len(models) * 36 + file_count * 40
    head = struct.pack("<I", len(models))
    data = b""
    for name, files in models:
        head += name.encode().ljust(32, b"\0") + struct.pack("<I", len(files))
        for fname, content in files:
            head += fname.encode().ljust(32, b"\0") + struct.pack("<II", header_len + len(data), len(content))
            data += content
    assert len(head) == header_len
    return head + data


def own_wake_word():
    if not os.path.isdir(own_dir):
        return None
    found = [d for d in sorted(os.listdir(own_dir)) if d.startswith("wn") and os.path.isdir(os.path.join(own_dir, d))]
    if not found:
        return None
    if len(found) > 1:
        print("voice: more than one wake word in voice_models/ (%s) - using %s" % (", ".join(found), found[0]))
    name = found[0]
    folder = os.path.join(own_dir, name)
    files = []
    for fname in sorted(os.listdir(folder)):
        with open(os.path.join(folder, fname), "rb") as f:
            files.append((fname, f.read()))
    return name, files


table = os.path.join(project, env.GetProjectOption("board_build.partitions"))  # noqa: F821
offset = size = None
with open(table) as f:
    for row in csv.reader(line for line in f if line.strip() and not line.lstrip().startswith("#")):
        if row and row[0].strip() == "model":
            offset = row[3].strip()
            size = int(row[4].strip(), 0)

# Update 45: over Wi-Fi only the program is sent - the models stay on the chip
# (update 53: "custom" = ota_upload.py, before it "espota").
over_wifi = env.GetProjectOption("upload_protocol", "") in ("espota", "custom")  # noqa: F821

if over_wifi:
    print("voice: upload over Wi-Fi - the speech models already on the chip stay as they are")
elif not os.path.isfile(core_models):
    print("voice: srmodels.bin not found in the Arduino core (%s) - the voice models won't be uploaded" % core_models)
elif offset is None:
    print("voice: no 'model' partition in %s - the voice models won't be uploaded" % table)
else:
    image = core_models
    wake = own_wake_word()
    if wake:
        with open(core_models, "rb") as f:
            models = [m for m in unpack(f.read()) if not m[0].startswith("wn")]  # the core's wake word out
        models.insert(0, wake)
        blob = pack(models)
        build_dir = env.subst("$BUILD_DIR")  # noqa: F821
        os.makedirs(build_dir, exist_ok=True)
        image = os.path.join(build_dir, "srmodels.bin")
        with open(image, "wb") as f:
            f.write(blob)
        print("voice: wake word %s (from voice_models/) + the core's commands" % wake[0])
    if size is not None and os.path.getsize(image) > size:
        print("voice: the models (%d KB) don't fit the 'model' partition (%d KB)!" % (os.path.getsize(image) // 1024, size // 1024))
    env.Append(FLASH_EXTRA_IMAGES=[(offset, image)])  # noqa: F821
    print("voice: srmodels.bin (%d KB) -> %s" % (os.path.getsize(image) // 1024, offset))
