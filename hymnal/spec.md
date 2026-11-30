# xteink-mod — Spec

> Status: draft · Owner: Jehiel Martinez · Last updated: 2026-10-15

## 1. Summary

A personal fork of the **CrossPoint** firmware for my **Xteink X4 Classic**, adding two built-in apps:

1. **Himnario**: all 517 hymns of *Himnos y Cánticos del Evangelio*. I can find any hymn **by number** or **by title**, and browse by theme.
2. **Biblia** ⏸️ *deferred (2026-10-15): focus is the hymnal for now; the design below stays as notes.* The full **Reina-Valera 1960 (RV1960)**, with a fast book → chapter picker and smooth reading from chapter to chapter.

I build and flash the fork myself. This is a personal project, for me and one device, not something to publish or upstream.

## 2. Decision: fork CrossPoint (not "just an EPUB")

I considered a plain generated EPUB. It loses on the requirements that matter most:

- CrossPoint follows EPUB links only on touch devices, and the X4 has buttons only.
- There is no search inside a book, so "search by title" would mean flipping through an index.
- The chapter menu is a flat list moved with Left/Right, which is far too slow for 517 hymns or 1,189 chapters.

Upstream `SCOPE.md` rules out interactive apps, so this lives in **my own fork**. I'm fine building and flashing it myself.

*Fallback:* the data pipeline (§5) can still produce an EPUB later if that's ever useful (for example, for another reader). It is not the main goal.

## 3. Device and firmware context

| Item | What I know | Confirm? |
|---|---|---|
| Device | Xteink X4 Classic, ESP32-S3 (according to the CrossPoint README) | ⚠️ PSRAM size |
| Display | e-ink, about 480×800, grayscale | ⚠️ exact resolution |
| Input | Buttons only. Bottom: Back, Confirm, Left, Right. Side: Power, Up, Down. | ✅ |
| Firmware | CrossPoint Reader: C++, PlatformIO (`pio run --target upload`) | ✅ |
| UI framework | FreeInkUI activity bases (`UiListActivity` and related classes), documented in `docs/contributing/touch-and-ui.md` | ✅ |
| Existing pieces to reuse | Library title search (needs some text input: an on-screen keyboard?), bookmarks, custom SD-card fonts, SD-card caching | ⚠️ check the code |
| Storage | microSD card; app data lives there | ✅ |

## 4. Goals and non-goals

### Goals
- **G1:** Open any hymn by number in **≤ 4 button presses** from the app's home screen.
- **G2:** Find a hymn by part of its title, ignoring accents (`senor` matches `Señor`).
- **G3:** Open any Bible book and chapter in **≤ 4 presses** from the app's home screen.
- **G4:** Clean e-ink typography with correct Spanish characters (á é í ó ú ñ ü ¿ ¡). Verse and stanza numbers visible but out of the way.
- **G5:** Next/previous **stanza or chorus** (hymns) or **page or chapter** (Bible) with one press, never through a menu. Changing to another hymn is deliberate (§6.2).
- **G6:** Reproducible: scripts turn the sources into the SD-card data files. Formatting fixes are a re-run, not hand edits.
- **G7:** Both apps reopen where I left off.

### Non-goals (for now)
- Sheet music, chords or audio.
- Other translations, parallel texts, commentaries or Strong's numbers.
- Notes or highlights.
- Upstreaming, or distributing the binary or the data.
- Touch support.

## 5. Content and data pipeline

### 5.1 Himnario source: himnosycanticosdelevangelio.org
- **Index:** https://www.himnosycanticosdelevangelio.org/himnos/ lists hymns **001–517** on one page, as `NNN – Título`.
- **Hymn pages:** `https://www.himnosycanticosdelevangelio.org/himnos/NNN-slug/`, for example `/himnos/001-a-casa-vete/`. The slug is the title without accents. Get URLs from the index page; don't build them from titles.
- **Hymn page content:**
  - **Lyrics:** stanzas are paragraphs, with a `<br>` between lines. Stanzas are **not numbered**. The chorus is a paragraph that starts with the text label `Coro:`.
  - **Información:** Autor, Música, Traductor, Métrica, Tono, Tempo, **Temática**, **Subtemática**, **Versículos sugeridos** (for example `Mr. 5:19 | Hch. 10:42-43`).
- **Other sections on the site (optional):** alphabetical order, Temáticas, Subtemáticas, and **Coros** (a separate collection of choruses, a stretch goal).
- **robots.txt** only disallows `/wp-admin/`. The footer says "© Himnos y Cánticos del Evangelio — Todos los derechos reservados."

**Scraper rules:**
- Rate-limit politely (about 1 request per second) and identify with a User-Agent.
- Cache the raw HTML in `sources/` so each page is fetched once.
- Scraped content stays local and **is never committed** (`sources/`, `data/` and `dist/` are git-ignored in `hymnal/.gitignore`), because this is personal use only.

### 5.2 Biblia source: github.com/josevladimir/bible-json
- Scope: 66 books, 1,189 chapters, 31,102 verses.
- **Use `origen/<libro>.txt`** (66 files, UTF-8), not `procesados/*.js`. Each line is an SQL-style tuple with explicit coordinates:
  ```
  (43, 21, 25, 'Y hay también otras muchas cosas que hizo Jesús, ...'),
  ```
  Fields: book number in canonical order (1 = Génesis … 66 = Apocalipsis), chapter, verse, text. Parse with a regex, not by fixed character offsets as the repo's `index.js` does.
- **Poetry line breaks** are marked with a literal `/n` (for example in Salmos: `'/nBienaventurado el varón… /nNi estuvo…'`). Keep them as line breaks so poetry displays in lines.
- **Known data issues:**
  - Accents on capital letters are missing: "El" appears where RV1960 prints "Él" (0 occurrences of "Él" in Génesis, Salmos and Juan). A blind replacement isn't safe because the article "El" is also common, so accept this for v1 (Q5).
  - No section headings or Psalm superscription headers.
  - Validation must confirm the counts and catch any escaped quotes.
- The repo is MIT-licensed, but the RV1960 text itself is © Sociedades Bíblicas Unidas. Same rule: kept local and never committed.

### 5.3 Pipeline

```
hymnal/tools/ (Python; run from the repo root with `hymnal` as the root argument, so outputs land in hymnal/)
  scrape_hymns.py   → sources/hymns/*.html          (cached raw pages)
  parse_hymns.py    → data/hymns.json
  import_bible.py   → data/bible.json
  validate.py       → checks counts, encoding, empty stanzas/verses
  build.py          → data/hymns.json, dist/sd/himnario/*   (hymns; Bible deferred)
```

**Canonical JSON**
```jsonc
// hymns.json: sections stored once, plus a singing order that may repeat the chorus
{ "number": 1, "title": "A casa vete",
  "sections": [ { "id": "1", "kind": "stanza", "lines": ["...", "..."] },
                { "id": "C", "kind": "chorus", "lines": ["...", "..."] },
                { "id": "2", "kind": "stanza", "lines": [...] }, ... ],
  "order": ["1", "C", "2", "C", "3", "C", "4", "C"],
  "author": "Anónimo", "music": "Robert Harkness", "translator": "Jaime Clifford",
  "meter": "M.R.D.", "key": "F", "theme": "Evangelización",
  "subtheme": "Testimonio del evangelio", "verses": ["Mr 5:19", "Hch 10:42-43"] }

// bible.json
{ "books": [{ "id": "GEN", "name": "Génesis", "abbrev": "Gn", "testament": "AT",
              "chapters": [["En el principio creó Dios...", ...], ...] }] }
```

**Validation:**
- Hymn numbers 1–517 with none missing.
- Every hymn has at least one stanza.
- Bible totals are 66 / 1,189 / 31,102.
- Text is UTF-8 NFC, with no leftover HTML entities.

### 5.4 SD-card data format
Use pre-built files that the firmware can **seek into** without parsing everything, because RAM is limited:
- `/himnario/hymns.dat`: text records stored back to back, plus `hymns.idx` (binary: number → offset and length).
- `/himnario/titles.txt`: `folded title|number|title` lines sorted by folded title, used for search and the A–Z index.
- *(later)* `/himnario/themes.idx`: theme → list of hymn numbers.
- `/bible/books.idx` and `/bible/chNNN.dat` (or one file plus an offset index per book and chapter).
- A small header with a format version, so firmware and data mismatches are detected.

## 6. Firmware apps

Both apps are new activities in the fork, built on FreeInkUI, and reached from the CrossPoint home or menu.

### 6.1 Himnario
- **Home (v1, built):** Abrir por número · Buscar por título · Índice alfabético · Último: NNN Título. *(Later: Por tema, Favoritos.)*
- **Abrir por número (built):** a 3-digit entry. Left/Right move between digits, side Up/Down change the digit, and Confirm opens the hymn. It starts on the last-opened number, and the hymn's title is previewed live under the digits.
- **Buscar por título (built):** CrossPoint's on-screen keyboard, then a result list. A hymn matches when every typed word appears in its title, ignoring accents, ñ and case. Titles that start with the query come first.
- **Índice alfabético (built):** all titles A–Z (the same list, unfiltered).
- **Por tema (later):** Temática → Subtemática → list of hymns.
- **Hymn view:** "singing mode", see §6.2.
- **Stretch:** "Versículos sugeridos" opens the passage in the Biblia app.

### 6.2 Singing mode (hymn view)

**The problem:** I'm reading while singing, on a small e-ink screen. A whole hymn (often 4 stanzas plus a chorus) won't fit at a readable size. Ordinary page breaks would split stanzas mid-line and hide the chorus somewhere in the middle. E-ink page turns are slow and flash, so I can't scroll freely while singing.

**Core idea: one section per screen.** A section is a stanza or the chorus. Navigation moves between **sections**, not pages, so a stanza is never split across screens and every flip lands at the start of what I sing next.

```
┌────────────────────────────┐
│ 001 · A casa vete     2/4  │  small header: number · title · position
│ ● ● ○ ○  C                 │  section map: stanzas done/current, chorus
├────────────────────────────┤
│                            │
│ 2                          │
│ Line one of stanza two     │  large font, auto-fitted (see below)
│ Line two of stanza two     │
│   continued wrapped text   │  wrapped lines get a hanging indent
│ Line three                 │
│ Line four                  │
│                            │
└────────────────────────────┘
```

**Chorus: stored once, one press away.** The chorus is printed once (in the data and on screen, never duplicated), and navigation brings it to me:
- **Next/Previous follow the singing order:** 1 → C → 2 → C → 3 → C → … The `order` list is built by the parser from where `Coro:` appears. Pressing Next after stanza 2 shows the chorus. Pressing Next again shows stanza 3, because the app remembers which stanza I came from.
- **Chorus toggle (one button):** jump to the chorus from anywhere, and press again to return to the stanza I was on. This covers "where was the chorus again?" and churches that repeat it irregularly.
- **Setting "Coro automático" (on by default):** turn it off and Next goes 1 → 2 → 3, with the chorus reachable only through the toggle.

**Button map (singing mode):**

| Button | Action |
|---|---|
| Right / Side Down | Next section (in singing order) |
| Left / Side Up | Previous section |
| Confirm | Chorus ↔ back to the stanza I was on |
| Confirm (hold) | *(later)* Section map: jump straight to 1, 2, 3, 4, C |
| Back | Back to the hymn list or search |

The side buttons duplicate Next/Previous so I can hold the device in one hand while singing.

**Changing hymn on purpose only.** After the last section, Next shows an end card with the hymn's details and "Siguiente: 002 A Jesucristo ven". Moving to the next hymn needs Confirm, so a stray press during the last verse never jumps to another hymn.

**Auto-fit font size per hymn:**
- At open, choose the **largest size from a fixed set** (for example 4 sizes of the chosen font) at which **every** section of that hymn fits on one screen.
- The size stays the same within a hymn, so the text doesn't jump in size between stanzas.
- If even the smallest size can't fit a section (a rare, very long stanza), split it at a line boundary into "2a / 2b", shown as such in the header.
- Default maximum is **16pt** (tested on the device: 18pt filled the screen even for a short hymn). A user setting may later cap the maximum size or force a fixed one.
- The build pipeline uses the same font and screen size to **report hymns that need splitting**, so surprises show up on the PC, not in church.

**E-ink refresh:**
- Use a fast partial refresh for section changes.
- Use a full refresh when opening a hymn and every *N* flips (a setting) to clear ghosting.
- Lay out the next section in advance, while I'm still singing the current one, so the flip feels instant.

**Info:** the hymn details (words, music, translation, key, theme, suggested verses) are shown on the end card. They are never in the singing sequence.

**Orientation:** portrait by default. Lyric lines are short, about 30–45 characters. Try landscape in the M0 prototype, and keep it as a setting if it reads better.

### 6.3 Biblia
- **Picker:** a list of books grouped AT/NT (66 entries) → chapter grid → open. Optional verse jump.
- **Reader:**
  - **Flowing paragraphs:** verses run on one after another, each starting with a small superscript verse number. Verses don't start on new lines. The whole chapter is one paragraph, because the source has no paragraph markers.
  - Poetry verses (those containing `/n`, such as in Salmos and Proverbios) still break at their `/n` markers, so poetry reads in lines inside the flow.
  - Left/Right turn pages, and continue into the next chapter, including across books.
  - A "Libro · Capítulo" heading at each chapter start.
- **Remembers** the last position. Bookmarks via the app's own list (or reuse CrossPoint's bookmark storage if it fits).
- **Later:**
  - Reference entry (`Jn 3:16`).
  - Full-text search, which needs an inverted index on the SD card.

### 6.4 Rendering
- Reuse CrossPoint's text layout and font engine (hyphenation, kerning, SD-card fonts) rather than writing a new renderer, if the internals allow it.
- Choose a serif font with full Latin-1 coverage that reads well on e-ink (Literata, Charis SIL or Gentium).

## 7. Risks
- **Rebasing my fork:** keep the changes contained (new activity files, plus a small hook in the home menu) so rebasing onto upstream stays cheap.
- **RAM:** the S3 should have more headroom than the C3, but never load a whole text into memory. Always seek through an index.
- **Reusing the text layout:** the reader engine may be tied closely to EPUB. Fallback: a simple word-wrap renderer for plain verses and lyrics.
- **Scraper fragility:** the site's markup could change. Cache the HTML once and parse it offline.
- **No OTA:** I give up upstream OTA updates and flash my fork instead.

## 8. Milestones

1. ✅ **M0, toolchain** (done 2026-10-15; prototype flashed, lyrics capped at 16pt after device test):
   - Fork CrossPoint, then build and flash it unmodified onto the X4 Classic.
   - Add a "hello world" activity reachable from the home screen.
   - Read a file from the SD card in it.
   - Prototype the singing-mode screen with one hard-coded hymn, to tune font sizes, try portrait vs landscape, and measure partial-refresh speed.
2. **M1, hymn data:**
   - The scraper, parser and validator produce `hymns.json` with all 517 hymns, including `sections` and `order`.
   - A fit report lists hymns that need a section split.
3. **M2, Himnario v1:**
   - SD data files.
   - Search by number and by title.
   - Singing mode (§6.2).
   - Use it in real services for a couple of weeks.
4. ⏸️ *Deferred.* **M3, Bible data:** import `origen/*.txt` from bible-json, then validate the totals (66 / 1,189 / 31,102).
5. ⏸️ *Deferred.* **M4, Biblia v1:** book/chapter picker, reader, and resume.
6. **M5, extras:**
   - Browse by theme, favorites and recents.
   - Links from a hymn's suggested verses into the Bible app.
   - Reference entry, and the Coros collection.
   - A proper Himnario icon on the home menu (for example a music or book icon from the Lucide set already in `freeink-sdk/libs/assets/Icons/lucide`). The prototype borrows the generic `Text` icon.

## 9. Open questions
- **Q1:** Does CrossPoint have a reusable text-input (keyboard) widget, as used by library search?
- **Q2:** Can the reader's layout and font engine render arbitrary text, or is it tied to EPUB?
- **Q3:** ~~Chorus once or repeated?~~ **Decided:** stored and shown once, and reached through the singing order and the chorus toggle (§6.2).
- **Q4:** ~~RV1960 source?~~ **Decided:** github.com/josevladimir/bible-json, `origen/*.txt`.
- **Q5:** ~~Bible layout?~~ **Decided:** flowing paragraphs (§6.3). "El" is kept as the source has it, with no accent restoration.
- **Q9:** Does the hymn site's markup have any variations (chorus before the first stanza, two different choruses, "Coro final", unlabeled repeats)? The parser should flag them rather than guess.
- **Q6:** Does the site's 517-hymn numbering match my printed hymnal's edition?
- **Q7:** Exact display resolution, and PSRAM on the X4 Classic.
- **Q8:** Should the title search also match first lines?

## 10. References
- CrossPoint Reader: https://github.com/crosspoint-reader/crosspoint-reader
  - `USER_GUIDE.md`, `SCOPE.md`, `docs/contributing/touch-and-ui.md`, `docs/sd-card-fonts.md`, `docs/file-formats.md`
- Hymn source: https://www.himnosycanticosdelevangelio.org/himnos/
- Bible source: https://github.com/josevladimir/bible-json (`origen/*.txt`)
