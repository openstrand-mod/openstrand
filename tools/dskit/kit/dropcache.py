"""Drops the operating system's cached pages of every file under the given folders (posix_fadvise DONTNEED), so a big
read of game files does not keep the host's memory. Usage: dropcache.py DIR..   Prints the number of files touched."""
import os, sys
n = 0
if not sys.argv[1:] or sys.argv[1] in ('-h', '--help'): print(__doc__); sys.exit(0 if sys.argv[1:] else 2)
for root in sys.argv[1:]:
    for d, ds, fs in os.walk(root):
        ds[:] = [x for x in ds if not d.startswith('/proc')]
        for f in fs:
            p = os.path.join(d, f)
            try:
                if os.path.islink(p): continue
                fd = os.open(p, os.O_RDONLY | os.O_NOFOLLOW)
                try: os.posix_fadvise(fd, 0, 0, os.POSIX_FADV_DONTNEED); n += 1
                finally: os.close(fd)
            except OSError: pass
print('files', n)
