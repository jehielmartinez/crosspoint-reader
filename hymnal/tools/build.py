"""Parse cached hymn pages and build the SD-card hymnal.

Usage: python3 hymnal/tools/build.py hymnal

Reads  sources/hymns/NNN.html  (from scrape.py)
Writes data/hymns.json         canonical data
       dist/sd/himnario/hymns.dat     all hymns, back to back (record format below)
       dist/sd/himnario/hymns.idx     binary index: number -> offset, length
       dist/sd/himnario/titles.txt    search list, sorted by folded title

hymns.dat record (UTF-8 lines, same shape as the prototype's sample.hym):
  H|<number>|<title>
  O|<section ids in singing order>
  I|<field>|<value>          zero or more: author, music, translator, meter,
                             key, tempo, theme, subtheme, verses ("; "-joined)
  S|<section id>|<stanza|chorus>
  <lyric lines>

hymns.idx: "HYMI" + u16 version + u16 count, then per hymn sorted by number:
  u16 number, u32 offset, u32 length  (little endian)

titles.txt: one line per hymn, "<folded title>|<number>|<title>"
"""

import json
import pathlib
import struct
import sys
import unicodedata

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from parse_hymn import parse_hymn  # noqa: E402

INDEX_VERSION = 1
INFO_FIELDS = ["author", "music", "translator", "meter", "key", "tempo", "theme", "subtheme", "verses"]


def fold(text: str) -> str:
    """Lowercase, no accents (ñ -> n too), punctuation to spaces, single spaces."""
    decomposed = unicodedata.normalize("NFD", text.lower())
    plain = "".join(c for c in decomposed if not unicodedata.combining(c))
    cleaned = "".join(c if c.isalnum() else " " for c in plain)
    return " ".join(cleaned.split())


def record(hymn: dict) -> str:
    lines = [f"H|{hymn['number']}|{hymn['title']}", "O|" + " ".join(hymn["order"])]
    for field in INFO_FIELDS:
        value = hymn.get(field)
        if value:
            lines.append(f"I|{field}|{'; '.join(value) if isinstance(value, list) else value}")
    for section in hymn["sections"]:
        lines.append(f"S|{section['id']}|{section['kind']}")
        lines.extend(section["lines"])
    return "\n".join(lines) + "\n"


def main() -> None:
    root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    pages = sorted((root / "sources" / "hymns").glob("[0-9][0-9][0-9].html"))
    hymns, problems = [], []
    for page in pages:
        try:
            hymn = parse_hymn(page.read_text(encoding="utf-8"))
        except ValueError as error:
            problems.append(f"{page.stem}: parse failed: {error}")
            continue
        if hymn["number"] != int(page.stem):
            problems.append(f"{page.stem}: page says number {hymn['number']}")
        for warning in hymn["warnings"]:
            problems.append(f"{page.stem}: {warning}")
        if any("|" in line for s in hymn["sections"] for line in s["lines"]) or "|" in hymn["title"]:
            problems.append(f"{page.stem}: '|' in text")
        hymns.append(hymn)

    hymns.sort(key=lambda h: h["number"])
    numbers = [h["number"] for h in hymns]
    if numbers:
        missing = sorted(set(range(1, max(numbers) + 1)) - set(numbers))
        if missing:
            problems.append(f"missing numbers: {missing}")

    data_dir = root / "data"
    data_dir.mkdir(exist_ok=True)
    (data_dir / "hymns.json").write_text(json.dumps(hymns, ensure_ascii=False, indent=1), encoding="utf-8")

    sd_dir = root / "dist" / "sd" / "himnario"
    sd_dir.mkdir(parents=True, exist_ok=True)
    blob = bytearray()
    index = bytearray(b"HYMI" + struct.pack("<HH", INDEX_VERSION, len(hymns)))
    for hymn in hymns:
        encoded = record(hymn).encode("utf-8")
        index += struct.pack("<HII", hymn["number"], len(blob), len(encoded))
        blob += encoded
    (sd_dir / "hymns.dat").write_bytes(bytes(blob))
    (sd_dir / "hymns.idx").write_bytes(bytes(index))
    titles = sorted((fold(h["title"]), h["number"], h["title"]) for h in hymns)
    (sd_dir / "titles.txt").write_text("".join(f"{f}|{n}|{t}\n" for f, n, t in titles), encoding="utf-8")

    choruses = sum(1 for h in hymns if any(s["kind"] == "chorus" for s in h["sections"]))
    longest = max(hymns, key=lambda h: max(len(s["lines"]) for s in h["sections"]), default=None)
    print(f"{len(hymns)} hymns, {choruses} with a chorus, hymns.dat {len(blob) // 1024} KB")
    if longest:
        lines = max(len(s["lines"]) for s in longest["sections"])
        print(f"longest section: hymn {longest['number']} ({lines} lines)")
    print(f"{len(problems)} problem(s)" + (":" if problems else ""))
    for problem in problems:
        print("  " + problem)


if __name__ == "__main__":
    main()
