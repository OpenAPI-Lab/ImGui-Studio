"""Stage the approved logo assets using the filenames CPack expects."""

import sys
from pathlib import Path
from shutil import copyfile


def write_icons(destination):
    assets = Path(__file__).resolve().parent.parent / "assets"
    destination.mkdir(parents=True, exist_ok=True)
    for extension in ("png", "ico", "icns"):
        copyfile(assets / f"app-icon.{extension}", destination / f"imgui-studio.{extension}")


if __name__ == "__main__":
    write_icons(Path(sys.argv[1]))
