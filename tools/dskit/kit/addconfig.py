"""DSKIT_ADD_CONFIG: extra mod.json keys for every copy a smoke launches (a JSON object of booleans, numbers, strings).

ds.py applies it at launch, after the smoke wrote its own config. A key the smoke already wrote keeps the smoke's value,
so a smoke's own apply-off control stays a control; the rest are added. It is how several features are run together in a
smoke that was written for one of them. The smoke's own ending puts the copy's clean mod.json back.
"""
import json
import os
from pathlib import Path

ENV = 'DSKIT_ADD_CONFIG'


def wanted(env=None):
    """The keys asked for ({} when the variable is unset or empty); SystemExit when it is not a flat JSON object."""
    text = (os.environ if env is None else env).get(ENV, '').strip()
    if not text:
        return {}
    try:
        keys = json.loads(text)
    except ValueError as e:
        raise SystemExit(f'{ENV} is not JSON: {e}')
    if not isinstance(keys, dict) or any(not isinstance(v, (bool, int, str)) for v in keys.values()):
        raise SystemExit(f'{ENV} must be a JSON object of booleans, whole numbers and strings')
    return keys


def apply(path, env=None):
    """Adds the wanted keys to the mod.json at PATH (written whole, then moved into place): (added, kept as they were)."""
    keys = wanted(env)
    if not keys:
        return {}, {}
    path = Path(path)
    c = json.loads(path.read_text())
    added = {k: v for k, v in keys.items() if k not in c}
    kept = {k: c[k] for k in keys if k in c}
    if added:
        c.update(added)
        temp = path.with_name(path.name + '.add-tmp')
        temp.write_text(json.dumps(c))
        temp.replace(path)
    return added, kept
