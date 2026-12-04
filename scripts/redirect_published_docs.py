#!/usr/bin/env python3
"""Replace the legacy Pages documentation with redirects after the docs build."""

import argparse
from html import escape
from pathlib import Path
from urllib.parse import quote


DOCS_URL = 'https://espcontrol.app/'
ASSET_DIRECTORIES = {'firmware', 'webserver'}


def redirect_document(destination: str) -> str:
    href = escape(destination, quote=True)
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Page moved | EspControl</title>
<link rel="canonical" href="{href}">
<script>
const destination = new URL(document.querySelector('link[rel="canonical"]').href)
destination.search = location.search
destination.hash = location.hash
location.replace(destination)
</script>
<meta http-equiv="refresh" content="0; url={href}">
</head>
<body><h1>EspControl documentation has moved</h1><p><a href="{href}">Continue to the documentation</a>.</p></body>
</html>
"""


def write_redirects(dist: Path) -> int:
    if not (dist / 'index.html').is_file():
        raise SystemExit(f'No built documentation homepage in {dist}')

    count = 0
    for file in dist.rglob('*.html'):
        page = file.relative_to(dist)
        if page.parts[0] in ASSET_DIRECTORIES or page == Path('404.html'):
            continue
        suffix = 'index.html' if page.name == 'index.html' else '.html'
        route = page.as_posix().removesuffix(suffix)
        file.write_text(redirect_document(DOCS_URL + quote(route)), encoding='utf-8')
        count += 1
    return count


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dist', type=Path)
    args = parser.parse_args()
    print(f'Wrote {write_redirects(args.dist)} documentation redirects to {DOCS_URL}')
