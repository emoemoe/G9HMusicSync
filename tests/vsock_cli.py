#!/usr/bin/env python3
"""验证VSOCK固定CID与两个端口的命令帮助。"""

import subprocess
import sys
from pathlib import Path


def run(program, *args):
    return subprocess.run(
        [str(program), *args], text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE
    )


def main():
    program = Path(sys.argv[1] if len(sys.argv) > 1 else "build/musicsync").resolve()
    help_result = run(program, "--help")
    assert help_result.returncode == 0, help_result.stderr
    assert "--" + "cid" not in help_result.stdout, help_result.stdout
    assert "数据端口=9999" in help_result.stdout, help_result.stdout
    assert "控制端口=10000" in help_result.stdout, help_result.stdout
    version_result = run(program, "--version")
    assert version_result.returncode == 0, version_result.stderr
    assert "PEER_CID=2" in version_result.stdout, version_result.stdout
    override_result = run(program, "--" + "cid", "3")
    assert override_result.returncode != 0, override_result.stdout

    print("VSOCK固定配置通过：目标CID 2，数据端口9999，控制端口10000；命令行不能更改CID。")


if __name__ == "__main__":
    main()
