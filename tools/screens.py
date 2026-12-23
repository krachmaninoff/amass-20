"""Run the C fixtures; expand native-endian RGB565 without redrawing the UI."""

import array
from pathlib import Path
import subprocess
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
VIEWS = ("bench", "vernier", "locus")
STATES = ("edit", "max", "min", "crossed", "open")
SIZE = 240


def expand(word):
    r, g, b = word >> 11, (word >> 5) & 63, word & 31
    return (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)


def contrast(image, name):
    # Sample actual legend/ground rectangles after RGB565 quantization.
    boxes = {
        "bench": [(8, 124, 116, 140), (123, 124, 233, 140), (9, 147, 62, 157),
                  (177, 147, 232, 157), (70, 38, 170, 47)],
        "vernier": [(8, 38, 125, 55), (8, 139, 125, 156), (20, 118, 101, 125),
                    (20, 219, 101, 226), (10, 61, 110, 82)],
        "locus": [(40, 154, 222, 189), (40, 195, 222, 230)],
    }

    def luminance(rgb):
        def linear(x):
            return x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4
        return sum(k * linear(c / 255) for k, c in zip((.2126, .7152, .0722), rgb))

    ratios = []
    for box in boxes[name]:
        patch = image.crop(box)
        colors = patch.getcolors()
        if not colors or len(colors) < 2:
            raise ValueError(f"missing ink: {name} {box}")
        ground = max(colors)[1]
        for _, rgb in colors:
            if rgb != ground:
                dark, light = sorted((luminance(ground), luminance(rgb)))
                ratios.append((light + .05) / (dark + .05))
    print(f"{name} sampled legend minimum: {min(ratios):.2f}:1")
    if min(ratios) < 4.5:
        raise ValueError(f"legend contrast: {name}")


def main():
    subprocess.run([BUILD / "panel.exe", "--screens"], cwd=ROOT, check=True)
    sheet = Image.new("RGB", (SIZE * len(VIEWS), SIZE * len(STATES)))
    with (BUILD / "panel.rgb565").open("rb") as raw:
        for i, name in enumerate(VIEWS):
            for j, state in enumerate(STATES):
                words = array.array("H")
                words.fromfile(raw, SIZE * SIZE)
                img = Image.new("RGB", (SIZE, SIZE))
                img.putdata([expand(word) for word in words])
                sheet.paste(img, (i * SIZE, j * SIZE))
                if state == "edit":
                    contrast(img, name)
                    img.save(BUILD / f"panel-{name}.png")
                    zoom = img.resize((SIZE * 3, SIZE * 3), Image.Resampling.NEAREST)
                    zoom.save(BUILD / f"panel-{name}-3x.png")
        if raw.read(1):
            raise ValueError("unexpected frame count")
    sheet.save(BUILD / "panel-states.png")
    print("build/panel-{bench,vernier,locus}[-3x].png and build/panel-states.png")


if __name__ == "__main__":
    main()
