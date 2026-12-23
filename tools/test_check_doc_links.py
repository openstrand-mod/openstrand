#!/usr/bin/env python3
"""check_doc_links.py on a small tree: links that hold, a missing file, a missing heading, code that only looks like a link."""
from pathlib import Path
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_doc_links as c

with tempfile.TemporaryDirectory(prefix='doclinks-') as d:
    root = Path(d); (root/'docs').mkdir()
    (root/'a.md').write_text('# One *two* `three`\n## Same\n## Same\n[ok](docs/b.md#a-name) [here](#one-two-three) [second](#same-1) [out](https://example.com/x#y)\n'
                             '`[no](gone.md)`\n```\n[no](gone.md)\n```\nt[i](j)\n')
    (root/'docs/b.md').write_text('<a id="a-name"></a>\n# B\n[up](../a.md#same) [file](../docs)\n')
    assert c.problems(root, ['a.md', 'docs/b.md']) == [], c.problems(root, ['a.md', 'docs/b.md'])
    (root/'docs/b.md').write_text('# B\n[gone](../gone.md) [head](../a.md#nothing) [same](#c)\n')
    got = c.problems(root, ['a.md', 'docs/b.md'])
    assert len(got) == 4 and 'a.md: docs/b.md#a-name: no such heading' in got and sum('no such file' in g for g in got) == 1, got
print('doc links: checker ok')
