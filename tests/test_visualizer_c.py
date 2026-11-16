"""B.8: runs the visualizer's C tests (tests/c/) as part of `make test`.

The binaries are built by `make all` (visualizer/module.mk), which `make test`
runs first. See tests/c/test_viz_mirror.c and tests/c/test_viz_addresses.c.
"""
import subprocess

import pytest

from viz_helpers import TEST_BINARIES


@pytest.mark.parametrize("name", ["test_viz_mirror", "test_viz_addresses"])
def test_c_suite_passes(name):
    binary = TEST_BINARIES / name
    if not binary.exists():
        pytest.fail(f"{binary} is missing: run `make all` first")
    proc = subprocess.run([str(binary)], capture_output=True, text=True, timeout=300)
    print(proc.stdout)
    assert proc.returncode == 0, proc.stdout + proc.stderr
    assert ", 0 failures" in proc.stdout
