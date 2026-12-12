"""Every kit *_read.py runs under the copy's isolated Windows Python (Runtime.reader), where the script's folder is
not on sys.path. A reader that imports another kit module must put its own folder on sys.path before that import."""
import ast
import pathlib
import unittest

KIT = pathlib.Path(__file__).resolve().parent.parent / 'kit'


def problems(kit=KIT):
    local = {p.stem for p in kit.glob('*.py')}
    found = []
    for path in sorted(kit.glob('*_read.py')):
        tree = ast.parse(path.read_text(encoding='utf-8'))
        inserted_at = None
        for node in tree.body:
            if (isinstance(node, ast.Expr) and isinstance(node.value, ast.Call)
                    and ast.unparse(node.value.func) == 'sys.path.insert'):
                inserted_at = node.lineno if inserted_at is None else inserted_at
        for node in tree.body:
            names = []
            if isinstance(node, ast.Import):
                names = [a.name.split('.')[0] for a in node.names]
            elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
                names = [node.module.split('.')[0]]
            for name in names:
                if name in local and (inserted_at is None or inserted_at > node.lineno):
                    found.append(f'{path.name}:{node.lineno} imports {name} before its folder is on sys.path')
    return found


class ReaderImports(unittest.TestCase):
    def test_readers_put_their_folder_on_sys_path_first(self):
        self.assertEqual(problems(), [])

    def test_a_reader_without_the_insert_is_caught(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            kit = pathlib.Path(tmp)
            (kit / 'groupstate.py').write_text('X = 1\n')
            (kit / 'bad_read.py').write_text('import sys\nfrom groupstate import X\n')
            (kit / 'late_read.py').write_text('import os, sys\nfrom groupstate import X\n'
                                              'sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))\n')
            (kit / 'good_read.py').write_text('import os, sys\n'
                                              'sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))\n'
                                              'from groupstate import X\n')
            self.assertEqual(sorted(p.split(':')[0] for p in problems(kit)), ['bad_read.py', 'late_read.py'])


if __name__ == '__main__':
    unittest.main()
