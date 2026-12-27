import argparse
import base64
import csv
import html
import io
from pathlib import Path
import subprocess
import sys

from PIL import Image, ImageChops


root = Path(__file__).resolve().parents[1]
build = root / "build"
suite = build / "mealybug-tearoom-tests-master"


def capture(exe, rom, mode):
    data = subprocess.check_output([exe, mode, rom], timeout=30)
    with Image.open(io.BytesIO(data)) as image:
        if image.size != (160, 144) or image.mode != "L":
            raise ValueError(f"Unexpected frame format for {rom.name}")
        return image.copy()


def compare(actual, path):
    with Image.open(path) as source:
        expected = source.convert("L")
        if source.size != actual.size or source.convert("RGB").tobytes() != expected.convert("RGB").tobytes():
            raise ValueError(f"Invalid DMG reference {path}")
    delta = ImageChops.difference(expected, actual)
    mask = delta.point(lambda d: 255 if d else 0)
    count = mask.histogram()[255]
    first = ""
    if count:
        y = mask.getbbox()[1]
        x = mask.crop((0, y, 160, y + 1)).getbbox()[0]
        first = f"({x}, {y})"
    return expected, mask, count, first


def figure(label, image):
    buf = io.BytesIO()
    image.save(buf, format="PNG")
    data = base64.b64encode(buf.getvalue()).decode()
    return f'<figure><figcaption>{label}</figcaption><img alt="{label}" src="data:image/png;base64,{data}"></figure>'


def main():
    parser = argparse.ArgumentParser(description="Compare DMG frames using Pillow")
    parser.add_argument("--config", choices=["Debug", "Release"], default="Debug")
    args = parser.parse_args()
    exe = build / args.config / "GameBoyTests.exe"
    if not exe.exists():
        exe = build / "GameBoyTests"
    cases = [("dmg-acid2", build / "dmg-acid2.gb", build / "reference-dmg.png", "--dump-acid")]
    for line in (root / "tools/mealybug.txt").read_text(encoding="utf-8-sig").splitlines():
        if line.strip():
            name = line.split()[0]
            cases.append((name, suite / (name + ".gb"), suite / "expected/DMG-blob" / (name + ".png"), "--dump-pixels"))
    rows = []
    sections = []
    for name, rom, path, mode in cases:
        actual = capture(exe, rom, mode)
        expected, mask, count, first = compare(actual, path)
        alternate = suite / "expected/DMG-CPU B" / path.name
        other = compare(actual, alternate)[2] if alternate.exists() else None
        rows.append((name, count, first, other))
        print(f"{name:<42} {count:5} pixels differ", flush=True)
        diff = Image.new("RGB", actual.size, "#17212d")
        diff.paste("#ff665a", (0, 0, 160, 144), mask)
        title = "Exact match" if not count else f"{count:,} / 23,040 differ · first pixel {first}"
        if other is not None:
            title += f" · DMG-CPU B alternate reference differs by {other:,}"
        images = figure("Reference", expected) + figure("Emulator", actual) + figure("Differences in red", diff)
        sections.append((count, f"<section><h2>{html.escape(name)}</h2><p>{title}</p><div>{images}</div></section>"))
    passed = sum(count == 0 for _, count, _, _ in rows)
    out = build / "frame-checks" / args.config
    out.mkdir(exist_ok=True, parents=True)
    with (out / "results.csv").open("w", newline="", encoding="utf-8") as file:
        writer = csv.writer(file)
        writer.writerow(["test", "different_pixels", "first_xy_zero_based", "alternate_DMG_CPU_B_different_pixels"])
        writer.writerows(rows)
    header = """<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>DMG frame checks</title><style>
body{font:16px system-ui;background:#101720;color:#ecf1f6;margin:3% auto;padding:0 3%;max-width:1000px}
h2{font-size:18px;overflow-wrap:anywhere}p,figcaption{color:#b6cfdf}section{border-top:1px solid #425065;padding:14px 0}
div{display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(min(240px,100%),1fr))}
figure{margin:0}img{width:100%;image-rendering:pixelated;margin-top:8px}</style>"""
    header += f"<h1>DMG frame checks · {args.config}</h1><p>{passed} of {len(rows)} exact matches. Largest differences first.</p>"
    header += "<p>Mealybug DMG-blob and dmg-acid2 references. Coordinates start at (0, 0) in the top left.</p>"
    (out / "index.html").write_text(header + "".join(s for _, s in sorted(sections, reverse=True)), encoding="utf-8")
    print(f"{passed}/{len(rows)} exact matches. Report at {out / 'index.html'}")
    return int(passed != len(rows))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        sys.exit(f"Frame check could not run: {error}")
