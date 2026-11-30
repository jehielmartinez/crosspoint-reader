"""Parse one hymn page from himnosycanticosdelevangelio.org.

Lyrics live under the "Himno" <h2> as <p> blocks (one per stanza or chorus),
with <br /> between lines. A chorus starts at a "Coro:" (or "Coro final:")
label, at the start of a paragraph or inside one.
"""

import html
import re

_TAG = re.compile(r"<[^>]+>")
# "Coro:" or "Coro final:" (the colon is required: lyrics can start with "Coro").
_CHORUS_LABEL = re.compile(r"^\s*(?:coro|estribillo)(\s+final)?\s*:\s*", re.IGNORECASE)


def _split_at_labels(lines: list) -> list:
    """[(label, lines)] where label is None (stanza), "" (chorus) or "final"."""
    blocks = []
    label, current = None, []
    for line in lines:
        match = _CHORUS_LABEL.match(line)
        if match:
            if current:
                blocks.append((label, current))
            label = "final" if match.group(1) else ""
            rest = line[match.end():].strip()
            current = [rest] if rest else []
        else:
            current.append(line)
    if current:
        blocks.append((label, current))
    return blocks


def _text(fragment: str) -> str:
    return html.unescape(_TAG.sub("", fragment)).replace("\xa0", " ").strip()


def _lyrics_block(page: str) -> str:
    start = re.search(r">\s*Himno\s*</h2>", page)
    if not start:
        raise ValueError("no 'Himno' heading")
    rest = page[start.end():]
    first_p = rest.find("<p")
    end = rest.find("</div>", first_p)
    if first_p < 0 or end < 0:
        raise ValueError("no lyric paragraphs after 'Himno'")
    return rest[first_p:end]


def parse_hymn(page: str) -> dict:
    title_match = re.search(r"<h1[^>]*>(.*?)</h1>", page, re.S)
    number_match = re.search(r"<h2[^>]*>\s*#(\d+)\s*</h2>", page)
    if not title_match or not number_match:
        raise ValueError("missing title or number")

    sections = []
    warnings = []
    stanza_count = 0
    chorus_count = 0
    for para in re.findall(r"<p[^>]*>(.*?)</p>", _lyrics_block(page), re.S):
        lines = [_text(part) for part in re.split(r"<br\s*/?>", para)]
        lines = [line for line in lines if line]
        # A chorus label can start the paragraph or sit inside a stanza's
        # paragraph; each label starts a new chorus section.
        for label, block in _split_at_labels(lines):
            if label is None:
                stanza_count += 1
                sections.append({"id": str(stanza_count), "kind": "stanza", "lines": block})
            elif label == "final":
                sections.append({"id": "CF", "kind": "chorus", "lines": block})
            else:
                chorus_count += 1
                section_id = "C" if chorus_count == 1 else f"C{chorus_count}"
                sections.append({"id": section_id, "kind": "chorus", "lines": block})

    if stanza_count == 0:
        warnings.append("no stanzas")

    return {
        "number": int(number_match.group(1)),
        "title": _text(title_match.group(1)),
        "sections": sections,
        "order": singing_order(sections),
        **parse_info(page),
        "warnings": warnings,
    }


_INFO_FIELDS = {
    "autor": "author",
    "música": "music",
    "traductor": "translator",
    "métrica": "meter",
    "tono": "key",
    "tempo": "tempo",
    "temática": "theme",
    "subtematica": "subtheme",
    "subtemática": "subtheme",
    "versículos sugeridos": "verses",
}


def parse_info(page: str) -> dict:
    """The "Información" tables: each lists its labels first, then the values."""
    info = {}
    for table in re.findall(r'<table class="jet-table.*?</table>', page, re.S):
        cells = [_text(c) for c in re.findall(r'<div class="jet-table__cell-text">(.*?)</div>', table, re.S)]
        half = len(cells) // 2
        for label, value in zip(cells[:half], cells[half:]):
            key = _INFO_FIELDS.get(label.lower())
            if not key or not value or value.upper() == "N/A":
                continue
            if key == "verses":
                info[key] = [v.strip() for v in value.split("|") if v.strip()]
            else:
                info[key] = value
    return info


def singing_order(sections: list) -> list:
    """Sections in sung order: once a chorus has appeared, it follows every
    later stanza that isn't already followed by a printed chorus."""
    order = []
    last_chorus = None
    for i, section in enumerate(sections):
        order.append(section["id"])
        if section["kind"] == "chorus":
            last_chorus = section["id"]
            continue
        next_is_chorus = i + 1 < len(sections) and sections[i + 1]["kind"] == "chorus"
        if last_chorus and not next_is_chorus:
            order.append(last_chorus)
    return order
