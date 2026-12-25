#!/usr/bin/env python3
"""验证MusicSync分开连接数据Socket和控制Socket。"""

import os
import math
import select
import socket
import struct
import subprocess
import sys
import tempfile
import time
import wave
from pathlib import Path


DATA_PATH = "/tmp/musicsync-data.sock"
CONTROL_PATH = "/tmp/musicsync-control.sock"


def read_exact(connection, size):
    data = bytearray()
    while len(data) < size:
        chunk = connection.recv(size - len(data))
        if not chunk:
            raise AssertionError("Socket在记录收完整前断开")
        data.extend(chunk)
    return bytes(data)


def read_record(connection):
    task = read_exact(connection, 1)[0]
    lengths = {0x01: 14, 0x02: 12}
    if task not in lengths:
        raise AssertionError(f"数据Socket收到不该出现的任务号0x{task:02X}")
    return bytes([task]) + read_exact(connection, lengths[task])


def make_test_music(directory):
    """生成短WAV，避免测试依赖项目曲库或外部音频文件。"""
    music_dir = directory / "music"
    music_dir.mkdir()
    samples = bytearray()
    for index in range(44100):
        value = int(10000 * math.sin(2 * math.pi * 440 * index / 44100))
        samples.extend(struct.pack("<h", value))
    with wave.open(str(music_dir / "test-tone.wav"), "wb") as output:
        output.setnchannels(1)
        output.setsampwidth(2)
        output.setframerate(44100)
        output.writeframes(samples)


def main():
    executable = Path(sys.argv[1] if len(sys.argv) > 1 else "build/musicsync").resolve()
    if not executable.is_file():
        raise SystemExit(f"找不到应用：{executable}")
    run_directory = tempfile.TemporaryDirectory(prefix="musicsync-ipc-test-")
    make_test_music(Path(run_directory.name))

    # 不抢占正在运行的同事服务，测试发现路径已存在时直接失败。
    listeners = []
    for path in (DATA_PATH, CONTROL_PATH):
        if os.path.exists(path):
            raise SystemExit(f"测试Socket路径已被占用：{path}")
        listener = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        listener.bind(path)
        listener.listen(1)
        listener.settimeout(5)
        listeners.append(listener)

    process = None
    peers = []
    try:
        process = subprocess.Popen(
            [str(executable)],
            cwd=run_directory.name,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        for listener in listeners:
            peer, _ = listener.accept()
            peer.settimeout(5)
            peers.append(peer)

        data_peer, control_peer = peers
        # 默认歌曲解码耗时长短与曲库内容有关，先等应用明确进入交互循环。
        readable, _, _ = select.select([process.stdout], [], [], 30)
        if not readable:
            raise AssertionError("应用30秒内没有完成默认歌曲加载")
        ready_line = process.stdout.readline()
        if "已加载默认歌曲" not in ready_line:
            raise AssertionError(f"应用未进入交互状态：{ready_line!r}")

        # 0x701开始命令故意拆成两次write，覆盖SOCK_STREAM的分段读取。
        command = bytes((0x03, 0x01, 0x07, 0x00, 0x80, 0x01))
        control_peer.sendall(command[:2])
        time.sleep(0.02)
        control_peer.sendall(command[2:])

        motor = read_record(data_peer)
        light = read_record(data_peer)
        assert motor[0] == 0x01 and motor[1:5] == bytes((0x00, 0x07, 0x00, 0x80)), motor.hex(" ")
        assert len(motor) == 15, len(motor)
        assert light[0] == 0x02 and light[1:5] == bytes((0x03, 0x07, 0x00, 0x80)), light.hex(" ")
        assert len(light) == 13, len(light)

        # 两条连接职责隔离：控制连接只由测试端发送命令，不应收到电机/灯光数据。
        control_peer.settimeout(0.15)
        try:
            unexpected = control_peer.recv(1)
        except socket.timeout:
            unexpected = b""
        assert unexpected == b"", f"控制Socket意外收到应用数据：{unexpected!r}"

        process.stdin.write("quit\n")
        process.stdin.flush()
        stdout, stderr = process.communicate(timeout=5)
        assert process.returncode == 0, f"应用退出码{process.returncode}\n{stdout}\n{stderr}"
        assert "[0x701] code=1" in stdout, stdout
        assert "[SOCKET control RX]" in stderr, stderr
        assert "[SOCKET data TX]" in stderr, stderr
        assert "can_id=0x80000700" in stderr, stderr
        assert "can_id=0x80000703" in stderr, stderr
        print("双Socket进程间通信通过：数据连接收到任务01/02，控制连接收到分段任务03。")
        print("电机记录：" + motor.hex(" "))
        print("灯光记录：" + light.hex(" "))
    finally:
        if process is not None and process.poll() is None:
            process.kill()
            process.wait(timeout=5)
        for peer in peers:
            peer.close()
        for listener in listeners:
            listener.close()
        for path in (DATA_PATH, CONTROL_PATH):
            try:
                os.unlink(path)
            except FileNotFoundError:
                pass
        run_directory.cleanup()


if __name__ == "__main__":
    main()
