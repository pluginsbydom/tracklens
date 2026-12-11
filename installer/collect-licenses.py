"""Gather the license text of everything the installer ships, and fail if any is missing."""

import importlib.metadata
import re
import shutil
import sys
import sysconfig
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
OUT = REPO / "installer" / "build" / "licenses"
# Build tools: present in the environment, absent from the packaged worker.
BUILD_ONLY = {"altgraph", "pefile", "pip", "pywin32-ctypes", "pyinstaller-hooks-contrib", "setuptools", "wheel"}
LICENSE_NAME = re.compile(r"^(licen[cs]e|copying|notice|authors)", re.IGNORECASE)


def copy(source: Path, target: Path) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)


def main() -> int:
    cache = (REPO / "build-ninja" / "CMakeCache.txt").read_text(encoding="utf-8")
    juce = Path(re.search(r"^JUCE_SOURCE_DIR:STATIC=(.+)$", cache, re.MULTILINE).group(1))
    if OUT.exists():
        shutil.rmtree(OUT)

    missing = []
    for dist in importlib.metadata.distributions():
        name = dist.metadata["Name"]
        if name.lower() in BUILD_ONLY:
            continue
        # Some wheels record Windows separators.
        files = [Path(str(f).replace("\\", "/")) for f in dist.files or []]
        found = [f for f in files if LICENSE_NAME.match(f.name) and f.suffix not in {".py", ".pyc"}]
        for f in found:
            relative = "_".join(p for p in f.parts if p not in {"..", "."} and not p.endswith(".dist-info"))
            copy(Path(str(dist.locate_file(f))), OUT / "python" / f"{name}-{dist.version}" / relative)
        fallback = REPO / "installer" / "licenses-extra" / f"{name.lower()}.txt"
        if not found and fallback.is_file():
            copy(fallback, OUT / "python" / f"{name}-{dist.version}" / "LICENSE.txt")
        elif not found:
            missing.append(f"{name} {dist.version}")

    base = Path(sys.base_prefix)
    python_licenses = [p for p in (base / "LICENSE.txt", *sorted(base.glob("licenses/*"))) if p.is_file()]
    if not python_licenses:
        missing.append("Python")
    for p in python_licenses:
        copy(p, OUT / "python" / f"Python-{sysconfig.get_python_version()}" / p.name)

    copy(juce / "LICENSE.md", OUT / "JUCE" / "LICENSE.md")
    copy(juce / "JUCE.spdx.json", OUT / "JUCE" / "JUCE.spdx.json")
    for p in (juce / "modules").rglob("*"):
        if p.is_file() and LICENSE_NAME.match(p.name) and p.suffix.lower() in {"", ".txt", ".md"}:
            copy(p, OUT / "JUCE" / "_".join(p.relative_to(juce / "modules").parts))
    copy(REPO / "installer" / "AGPL-3.0.txt", OUT / "AGPL-3.0.txt")
    copy(REPO / "LICENSE", OUT / "LICENSE.txt")
    for p in (REPO / "assets").rglob("*"):
        if p.is_file() and (LICENSE_NAME.match(p.name) or p.name.upper() == "OFL.TXT"):
            copy(p, OUT / "assets" / "_".join(p.relative_to(REPO / "assets").parts))

    if missing:
        print("No license text found for: " + ", ".join(missing), file=sys.stderr)
        return 1
    print(f"Collected {sum(1 for p in OUT.rglob('*') if p.is_file())} license files.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
