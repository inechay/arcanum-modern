#!/usr/bin/env python3
"""Stage a Renaissance portrait pack from the GothLab source images."""
from pathlib import Path
import sys

from PIL import Image, ImageOps

source, output = map(Path, sys.argv[1:])
images = sorted(source.glob("*.jpg"), key=lambda image: int(image.stem))
if [int(image.stem) for image in images] != list(range(82)):
    raise SystemExit("Expected the complete GothLab 0–81 gallery")
if output.exists():
    raise SystemExit(f"Destination already exists: {output}")

legacy = output / "portrait-pack/portrait"
hd = output / "hd-portraits"
legacy.mkdir(parents=True)
hd.mkdir()
entries = []
for portrait_id, image in enumerate(images, start=1):
    basename = f"ANYgothhd{portrait_id:03d}"
    with Image.open(image) as original:
        square = ImageOps.fit(ImageOps.exif_transpose(original).convert("RGB"),
                              (512, 512), method=Image.Resampling.LANCZOS)
        square.save(hd / f"{basename}.png", optimize=True)
        for size, suffix in [(64, ""), (128, "_b")]:
            small = square.resize((size, size), Image.Resampling.LANCZOS)
            small.quantize(colors=256).save(legacy / f"{basename}{suffix}.bmp")
    entries.append(f"{{{portrait_id}}}{{{basename}}}\r\n")
(legacy / "userport.mes").write_bytes("".join(entries).encode("ascii"))
print(f"{len(entries)} portraits staged")
