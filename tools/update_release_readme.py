#!/usr/bin/env python3
"""Refresh the bilingual release summary in the README from the build version."""
import os
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
cmake = root / "experiments" / "kicklab" / "source" / "CMakeLists.txt"
match = re.search(r"^project\(KickLab VERSION (\d+\.\d+\.\d+) LANGUAGES", cmake.read_text(encoding="utf-8"), re.M)
if not match:
    raise SystemExit("Missing KICK Lab version in CMakeLists.txt.")
version = match[1]
notes_path = root / "docs" / "releases" / f"{version}.md"
notes = notes_path.read_text(encoding="utf-8").strip()
if "### Français" not in notes or "### English" not in notes:
    raise SystemExit(f"Add both French and English notes to {notes_path.name}.")

readme = root / "README.md"
start = "<!-- release-summary:start -->"
end = "<!-- release-summary:end -->"
original = readme.read_text(encoding="utf-8")
before, separator, rest = original.partition(start)
_, end_separator, after = rest.partition(end)
if not separator or not end_separator:
    raise SystemExit("Missing release summary markers in README.md.")
summary = f"\n## Version {version}\n\n{notes}\n"
readme.write_text(before + start + summary + end + after, encoding="utf-8", newline="\n")
if output := os.environ.get("GITHUB_OUTPUT"):
    with open(output, "a", encoding="utf-8") as file:
        file.write(f"version={version}\n")
print(version)
