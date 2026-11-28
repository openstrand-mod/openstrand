#!/usr/bin/env python3
"""Unit test for testports.py: claimed ports are never handed out twice, across processes too."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
os.environ['TMPDIR'] = tempfile.mkdtemp(prefix='testports-')  # a claim folder of its own
tempfile.tempdir = None
import testports  # noqa: E402


class PortsTest(unittest.TestCase):
    def test_ports_are_distinct_and_claimed(self):
        ports = [testports.free_port() for _ in range(200)]
        self.assertEqual(len(set(ports)), 200)
        self.assertFalse(testports.take(ports[0]))

    def test_release_frees_a_claim(self):
        port = testports.free_port()
        testports.release(port)
        self.assertTrue(testports.take(port))

    def test_a_claim_of_a_live_process_holds_and_a_dead_ones_does_not(self):
        port = testports.free_port()
        child = subprocess.Popen([sys.executable, '-c', 'import sys,time;print(1,flush=True);time.sleep(30)'], stdout=subprocess.PIPE)
        child.stdout.readline()
        path = Path(testports._dir()) / str(port)
        path.write_text(str(child.pid))
        testports._held.remove(str(path))
        self.assertFalse(testports.take(port))
        child.kill()
        child.wait()
        self.assertTrue(testports.take(port))

    def test_busy_port_is_refused(self):
        import socket
        s = socket.socket()
        s.bind(('0.0.0.0', 0))
        port = s.getsockname()[1]
        self.assertFalse(testports.take(port))
        s.close()

    def test_two_processes_get_different_ports(self):
        code = "import sys;sys.path.insert(0,%r);import testports,time;print(testports.free_port(),flush=True);time.sleep(2)" % str(Path(__file__).resolve().parent)
        env = dict(os.environ, TEST_PORT_BASE='24000')
        procs = [subprocess.Popen([sys.executable, '-c', code], stdout=subprocess.PIPE, text=True, env=env) for _ in range(8)]
        ports = [p.stdout.readline().strip() for p in procs]
        for p in procs:
            p.wait()
        self.assertEqual(len(set(ports)), 8, ports)
        self.assertTrue(all(24000 <= int(x) < 26000 for x in ports))


if __name__ == '__main__':
    unittest.main()
