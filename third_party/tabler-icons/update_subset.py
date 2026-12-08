"""Regenerate Studio's local outline subset from the pinned npm archive.

Run with FontTools 4.61.1. This script reads a local archive and uses no network.
"""
import argparse
import base64
import hashlib
import io
import json
from pathlib import Path
import re
import tarfile

from fontTools import subset
from fontTools.ttLib import TTFont


VERSION = "3.55.0"
ARCHIVE_SHA512 = "NeEfNiKxkoAk3u+IylOO8W5iznTPImCWHTdvgxJXkQb6WFydKm7m9AlC1htkPZOaDKta1lZuZ3pEphCnxgggDw=="
ROW = re.compile(r'^STUDIO_GLYPH\((\w+), "([a-z0-9-]+)", 0x[0-9a-f]+\)$', re.MULTILINE)
CSS_CODEPOINT = re.compile(r'\.ti-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9a-f]+)"')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    args = parser.parse_args()
    vendor = Path(__file__).resolve().parent
    mapping = vendor.parents[1] / "src/editor/studio_glyphs.inc"
    source = mapping.read_text(encoding="utf-8")
    archive_bytes = args.archive.read_bytes()
    digest = base64.b64encode(hashlib.sha512(archive_bytes).digest()).decode("ascii")
    if digest != ARCHIVE_SHA512:
        raise SystemExit(f"Expected the verified Tabler {VERSION} webfont archive.")
    with tarfile.open(fileobj=io.BytesIO(archive_bytes), mode="r:gz") as archive:
        def read(name):
            stream = archive.extractfile("package/" + name)
            if stream is None:
                raise ValueError(f"Missing regular file in archive: {name}")
            return stream.read()

        manifest = json.loads(read("package.json"))
        if (manifest["name"], manifest["version"]) != ("@tabler/icons-webfont", VERSION):
            raise SystemExit("Unexpected Tabler package identity.")
        catalog = dict(CSS_CODEPOINT.findall(read("dist/tabler-icons.css").decode("utf-8")))
        license_text = read("LICENSE")
        font_bytes = read("dist/fonts/tabler-icons.ttf")

    rows = ROW.findall(source)
    if not rows or len(rows) != source.count("STUDIO_GLYPH("):
        raise SystemExit("The icon mapping contains an invalid row.")
    missing = {name for _, name in rows} - catalog.keys()
    if missing:
        raise SystemExit("Names absent from the Tabler outline catalog: " + ", ".join(sorted(missing)))
    codepoints = {int(catalog[name], 16) for _, name in rows}
    with TTFont(io.BytesIO(font_bytes), recalcTimestamp=False) as font:
        if not codepoints <= font.getBestCmap().keys():
            raise SystemExit("The font does not contain all mapped glyphs.")
        options = subset.Options()
        options.recalc_timestamp = False
        maker = subset.Subsetter(options=options)
        maker.populate(unicodes=codepoints)
        maker.subset(font)
        binary = io.BytesIO()
        font.save(binary)

    updated = ROW.sub(
        lambda row: f'STUDIO_GLYPH({row[1]}, "{row[2]}", 0x{catalog[row[2]]})', source
    )
    (vendor / "tabler-outline.ttf").write_bytes(binary.getvalue())
    (vendor / "LICENSE").write_bytes(license_text)
    mapping.write_bytes(updated.encode("utf-8"))


if __name__ == "__main__":
    main()
