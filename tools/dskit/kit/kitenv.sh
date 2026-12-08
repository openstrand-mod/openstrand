# Sourced by the kit's shell tools: the same paths as kitenv.py (T tools, EV evidence, W mod checkout, DS_LAB the kit's
# root, SLOTS the copies' root, DSKIT_STATE the kit's state folder, DSKIT_SESSION the run's name).
unset T EV SAVE_BEFORE; _kit="$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")"
eval "$(python3 -B - "$_kit" <<'PY'
import sys; sys.path.insert(0, sys.argv[1]); import kitenv, shlex
for k, v in (('T', kitenv.TOOLS), ('DS_LAB', kitenv.DS), ('EV', kitenv.N + '-live'), ('SAVE_BEFORE', kitenv.N + '-save-before.json'),
             ('W', kitenv.W), ('DS_MOD', kitenv.W), ('SLOTS', str(kitenv.LAB)), ('SLOTS_WIN', kitenv.LAB_WIN),
             ('DSKIT_STATE', str(kitenv.STATE)), ('DSKIT_SESSION', kitenv.SESSION), ('RUN_ROOT', str(kitenv.RUN_ROOT)),
             ('WINPY', kitenv.WINPY[0]), ('DSKIT_LIVE_LOCK', str(kitenv.LIVE_LOCK))):
    print(f'export {k}={shlex.quote(v)}')
PY
)" || exit 2
[ -n "$T" ] || { echo "dskit: environment not resolved" >&2; exit 2; }
mkdir -p "$EV"
