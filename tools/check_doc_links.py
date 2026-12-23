#!/usr/bin/env python3
"""check_doc_links.py [FILE..]: every relative link in the repository's Markdown leads to a file that is there and a heading (or a
named anchor) in it. Default: every tracked *.md. Code blocks and `code` are not read. Exit status 1 with one line a broken link."""
import os
from pathlib import Path
import re
import subprocess
import sys
import urllib.parse

ROOT = Path(__file__).resolve().parent.parent


def slug(heading):
    """GitHub's anchor of a heading."""
    text = re.sub(r'!?\[([^\]]*)\]\([^)]*\)', r'\1', heading.strip()).replace('`', '').replace('*', '').lower()
    return re.sub(r'[^\w\- ]', '', text).replace(' ', '-')


def anchors(text):
    out, seen = set(re.findall(r'(?:id|name)="([^"]+)"', text)), {}
    for heading in re.findall(r'^#{1,6} (.+)$', re.sub(r'^```.*?^```', '', text, flags=re.S | re.M), re.M):
        key = slug(heading)
        count = seen.get(key, 0)
        seen[key] = count + 1
        out.add(f'{key}-{count}' if count else key)
    return out


def links(text):
    text = re.sub(r'^```.*?^```', '', text, flags=re.S | re.M)
    text = re.sub(r'`[^`\n]*`', '', text)
    return re.findall(r'\]\(([^)\s]+)(?: "[^"]*")?\)', text)


def problems(root, files):
    known, out = {}, []
    for name in files:
        text = (root/name).read_text(encoding='utf-8')
        for link in links(text):
            if re.match(r'[a-z][a-z0-9+.-]*:', link, re.I) or link.startswith('//'):
                continue
            path, _, anchor = urllib.parse.unquote(link).partition('#')
            target = os.path.normpath(os.path.join(os.path.dirname(name), path)) if path else name
            if not (root/target).exists():
                # An array index in prose (`t[i](j)`) is no link: only what looks like a path counts.
                if '/' in path or '.' in path:
                    out.append(f'{name}: {link}: no such file')
                continue
            if anchor and target.endswith('.md'):
                if target not in known:
                    known[target] = anchors((root/target).read_text(encoding='utf-8'))
                if anchor not in known[target]:
                    out.append(f'{name}: {link}: no such heading')
    return out


def main(argv):
    files = argv or subprocess.run(['git', 'ls-files', '*.md'], cwd=ROOT, capture_output=True, text=True, check=True).stdout.split()
    found = problems(ROOT, [f for f in files if (ROOT/f).exists()])
    print('\n'.join(found) if found else f'doc links: {len(files)} files, every link leads somewhere')
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
