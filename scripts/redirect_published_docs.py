#!/usr/bin/env python3
"""Stage redirects and compatibility web assets for the legacy Pages site."""

import argparse
from html import escape
from pathlib import Path
from shutil import copytree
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


def stage_legacy_site(dist: Path, output: Path) -> int:
    if not (dist / 'index.html').is_file():
        raise SystemExit(f'No built documentation homepage in {dist}')

    count = 0
    for file in dist.rglob('*.html'):
        page = file.relative_to(dist)
        if page.parts[0] in ASSET_DIRECTORIES:
            continue
        suffix = 'index.html' if page.name == 'index.html' else '.html'
        route = '' if page == Path('404.html') else page.as_posix().removesuffix(suffix)
        redirect = output / page
        redirect.parent.mkdir(parents=True, exist_ok=True)
        redirect.write_text(redirect_document(DOCS_URL + quote(route)), encoding='utf-8')
        count += 1

    copytree(dist / 'webserver', output / 'webserver')
    return count


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dist', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    print(f'Staged {stage_legacy_site(args.dist, args.output)} redirects to {DOCS_URL} and compatibility web assets')
