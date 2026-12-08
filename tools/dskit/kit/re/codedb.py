#!/usr/bin/env python3
"""Build the static code database of the pinned Death Stranding exe (see codedb.c).

  python3 codedb.py [IMAGE] [--db OUT] [--rebuild-tool] [--frame]

--frame also records rsp/rbp-based memory operands in the mem table (stack frame slots; off by default, it adds about a third).
OUT is written to OUT.tmp and renamed over OUT only when complete, so readers never see a half-built database. Run names.py
afterwards (it also splits the vtables).

IMAGE defaults to $DS_EXE, else the s0 test copy's ds.exe (copied to /tmp first: /mnt/c is slow). Build the data from YOUR copy
of the game: the database is derived from the game executable and is never shipped.
OUT defaults to <dsconfig state>/re/code.sqlite ($DSKIT_RE_DIR overrides the folder).
The C builder needs Capstone (x86 only, built statically from the PyPI source distribution, which
ships the C sources) and libsqlite3-dev. Both are fetched/built once into <state>/re/tools/.
Static analysis only: the game is never started.
"""
import os as _os
import sys as _sys
HERE = _os.path.dirname(_os.path.abspath(__file__))
_sys.path[:] = [p for p in _sys.path if _os.path.abspath(p or _os.curdir) != HERE]  # re.py here would shadow the standard `re`
import os, subprocess, sys, tarfile, shutil, tempfile, time, urllib.request
_sys.path.insert(0, _os.path.abspath(_os.path.join(HERE, "..", "..")))   # tools/dskit: dsconfig (this folder itself stays off sys.path)
import dsconfig

STATE = os.environ.get("DSKIT_RE_DIR") or os.path.join(str(dsconfig.STATE), "re")
TOOLS = os.path.join(STATE, "tools")
DEFAULT_EXE = os.environ.get("DS_EXE") or str(dsconfig.slot(0) / "ds.exe")
CAPSTONE_VER = "5.0.9"
CAPSTONE_URL = ("https://files.pythonhosted.org/packages/39/01/6516910f546fbb996068207b9dd0229b14bc8dae223114d5e0e27d3cad11/"
                "capstone-%s.tar.gz" % CAPSTONE_VER)


def tool_path():
    return os.path.join(TOOLS, "codedb")


def ensure_tool(force=False):
    exe = tool_path()
    src = os.path.join(HERE, "codedb.c")
    if not force and os.path.exists(exe) and os.path.getmtime(exe) >= os.path.getmtime(src):
        return exe
    os.makedirs(TOOLS, exist_ok=True)
    cap = os.path.join(TOOLS, "capstone-%s" % CAPSTONE_VER, "src")
    if not os.path.exists(os.path.join(cap, "libcapstone.a")):
        tgz = os.path.join(TOOLS, "capstone.tar.gz")
        if not os.path.exists(tgz):
            print("downloading capstone source", file=sys.stderr)
            urllib.request.urlretrieve(CAPSTONE_URL, tgz)
        with tarfile.open(tgz) as t:
            t.extractall(TOOLS)
        subprocess.check_call(["make", "-j4", "CAPSTONE_ARCHS=x86", "CAPSTONE_STATIC=yes", "CAPSTONE_SHARED=no", "libcapstone.a"],
                              cwd=cap, stdout=subprocess.DEVNULL)
    subprocess.check_call(["gcc", "-O2", "-Wall", "-Wno-misleading-indentation", "-o", exe, src, "-I" + os.path.join(cap, "include"),
                           os.path.join(cap, "libcapstone.a"), "-lsqlite3"])
    return exe


def build(image, out, frame=False):
    exe = ensure_tool()
    os.makedirs(os.path.dirname(out), exist_ok=True)
    t0 = time.time()
    subprocess.check_call([exe, image, out] + (['--frame'] if frame else []))
    print("built %s (%.1f MB) in %.1fs" % (out, os.path.getsize(out) / 1e6, time.time() - t0), file=sys.stderr)


def main(argv):
    image, out, force, frame = DEFAULT_EXE, os.path.join(STATE, "code.sqlite"), False, False
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--db":
            i += 1; out = argv[i]
        elif a == "--frame":
            frame = True
        elif a == "--rebuild-tool":
            force = True
        else:
            image = a
        i += 1
    if force:
        ensure_tool(True)
    if image.startswith("/mnt/"):  # /mnt/c is slow: work from a local copy
        d = tempfile.mkdtemp(prefix="codedb-")
        local = os.path.join(d, "ds.exe")
        shutil.copyfile(image, local)
        try:
            build(local, out, frame)
        finally:
            shutil.rmtree(d, ignore_errors=True)
    else:
        build(image, out, frame)


if __name__ == "__main__":
    main(sys.argv[1:])
