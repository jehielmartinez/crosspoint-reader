"""Download every hymn page once into sources/hymns/ (git-ignored).

Usage: python3 hymnal/tools/scrape.py hymnal

Pages already on disk are skipped, so the script can be re-run safely.
Requests are spaced DELAY_SECONDS apart.
"""

import pathlib
import re
import sys
import time
import urllib.request

INDEX_URL = "https://www.himnosycanticosdelevangelio.org/himnos/"
USER_AGENT = "xteink-mod personal hymnal (one-time copy, ~1 req/s)"
DELAY_SECONDS = 1.0


def fetch(url: str) -> str:
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(request, timeout=30) as response:
        return response.read().decode("utf-8")


def main() -> None:
    root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    out_dir = root / "sources" / "hymns"
    out_dir.mkdir(parents=True, exist_ok=True)

    index_path = out_dir / "index.html"
    if not index_path.exists():
        index_path.write_text(fetch(INDEX_URL), encoding="utf-8")
        time.sleep(DELAY_SECONDS)
    index = index_path.read_text(encoding="utf-8")

    urls = {}
    for url, number in re.findall(r'href="(https://www\.himnosycanticosdelevangelio\.org/himnos/(\d{3})-[^"/]+/)"', index):
        urls.setdefault(int(number), url)
    print(f"index lists {len(urls)} hymns ({min(urls)}-{max(urls)})")

    fetched = 0
    for number in sorted(urls):
        path = out_dir / f"{number:03d}.html"
        if path.exists():
            continue
        try:
            path.write_text(fetch(urls[number]), encoding="utf-8")
            fetched += 1
            if fetched % 25 == 0:
                print(f"  fetched {fetched} (at {number:03d})", flush=True)
        except Exception as error:  # keep going; a re-run retries missing pages
            print(f"  {number:03d} failed: {error}", file=sys.stderr, flush=True)
        time.sleep(DELAY_SECONDS)

    missing = [n for n in sorted(urls) if not (out_dir / f"{n:03d}.html").exists()]
    print(f"done: fetched {fetched} new, {len(urls) - len(missing)} on disk, missing {missing or 'none'}")


if __name__ == "__main__":
    main()
