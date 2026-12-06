#!/usr/bin/env python3
"""Release notes are the GitHub release's text, where a relative link points under the release page and goes nowhere.
`release_notes_links.py [FILE..]` lists every relative Markdown link in the notes (default: all of docs/releases/) and
fails if there is one; tools/package.py refuses to write the publish note for notes with one."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parent.parent
LINK = re.compile(r'\]\(([^)\s]+)\)')


def relative_links(text):
    return [t for t in LINK.findall(text) if not t.startswith(('https://', 'http://', 'mailto:'))]


def main(argv):
    files = [Path(a) for a in argv[1:]] or sorted((ROOT / 'docs' / 'releases').glob('*.md'))
    bad = [(f, t) for f in files for t in relative_links(f.read_text(encoding='utf-8'))]
    for f, t in bad:
        print('%s: relative link %s (use https://github.com/openstrand-mod/openstrand/blob/main/...)' % (f, t), file=sys.stderr)
    return 1 if bad else 0


if __name__ == '__main__':
    assert relative_links('[a](https://x/y) [b](../players/testers.md) [c](#top)') == ['../players/testers.md', '#top']
    sys.exit(main(sys.argv))
