"""The game-free head of another smoke, loaded for its readers and constants.

A smoke script runs its whole live scenario when imported (the part after its `entry()` call), so a second smoke that wants
the first one's pure helpers (line parsers, verdict rules) cannot import it. `load_head('convoytraps_smoke.py')` runs only
what stands before the `entry()` call, in a scope of its own, and returns it as a namespace. The game-free tests load the
heads the same way. Nothing here touches a game, a slot or Windows."""
import ast
from pathlib import Path
import types


def load_head(filename):
    path = Path(__file__).with_name(filename)
    tree = ast.parse(path.read_text())
    stop = next(i for i, n in enumerate(tree.body) if isinstance(n, ast.Expr) and isinstance(n.value, ast.Call)
                and getattr(n.value.func, 'id', '') == 'entry')
    scope = {'__name__': path.stem + '_head', '__file__': str(path)}
    exec(compile(ast.Module(tree.body[1:stop], []), str(path), 'exec'), scope)
    return types.SimpleNamespace(**{k: v for k, v in scope.items() if not k.startswith('__')})
