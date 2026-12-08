"""Imported first by the smoke tests: testenv's throw-away settings, with the run named `test`."""
import os
import testenv  # noqa: F401  (writes DSKIT_CONFIG before anything imports dsconfig)

os.environ['DSKIT_SESSION'] = 'test'
