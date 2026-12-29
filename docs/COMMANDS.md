# 命令入口

程序只有两种运行方式：离线分析，或交互运行。目标 VSOCK CID 固定为 `2`，不需要也不能从命令行设置。

## 程序入口

| 命令 | 用途 | Socket |
|---|---|---|
| `./musicsync --analyze` | 分析 `music/` 内所有歌曲，写 CSV、SVG 和分析文本 | 不连接 |
| `./musicsync` | 进入交互模式，等待终端或对端控制命令 | 连接 CID 2 的 9999 和 10000 |
| `./musicsync --audio` | 交互模式，并额外把声音送到电脑播放 | 两条 VSOCK，加电脑音频 TCP |
| `./musicsync --help` | 显示命令帮助 | 不连接 |
| `./musicsync --version` | 显示版本、编译开关和固定 CID | 不连接 |

交互模式从 `music/` 中按文件名排序的第一首歌开始待命。开始播放后，应用按音乐时间发送电机和灯光记录。启动前，对端必须已在 CID `2` 监听 VSOCK 端口 `9999` 和 `10000`。

## 终端交互命令

| 输入 | 用途 |
|---|---|
| `play` | 开始当前歌曲；暂停时恢复 |
| `pause` | 暂停 |
| `resume` | 恢复 |
| `stop` | 停止 |
| `prev` / `next` | 切换上一首 / 下一首并开始 |
| `intensity 0..3` | 设置电机强度，默认 0.9 |
| `color spectrum\|warm\|cool\|aurora` | 设置灯光颜色模式 |
| `status` | 查看当前歌曲和状态 |
| `help` | 显示终端命令 |
| `quit` | 停止并退出 |

对端控制端口收到任务 `03`、CAN ID `0x701`、命令码 `01` 时，效果与输入 `play` 相同。完整字节定义见[Socket 协议](SOCKET_QUICKSTART.md)。

## 板端分析和取回曲线

```sh
adb -s 0123459876 shell
cd /data/musicsync
./musicsync --analyze
exit
adb -s 0123459876 pull /data/musicsync/results/. results/g9h-board/
```

分析结果在板端 `results/<歌曲名>/`。要在 Orin 生成 PNG，可运行：

```sh
python3 tools/plot_curves.py --input-dir results/g9h-board/whiplash
```

## 构建和检查

Orin 原生构建与命令入口检查：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
python3 tests/vsock_cli.py build/musicsync
```

芯驰 Linaro GCC 7.3.1 交叉编译：

```sh
export QEMU_LD_PREFIX="$PWD/.cache/x86-root"
export G9H_TOOLCHAIN_ROOT="$PWD/.cache/toolchains/gcc-linaro-7.3.1-2018.05-x86_64-linux-gnu"
sh tools/build_g9h.sh
file build-g9h/musicsync
```

交叉产物保存在 `build-g9h/musicsync`；部署留档副本为 `build-g9h/musicsync-g9h-0.9.0`。完整部署脚本还会更新板端曲库，单独推送程序时按本次板端变更记录操作。

## 可选电脑音频

默认交互不播放声音。只有显式使用 `--audio` 才启用电脑播放；G9H 本身不访问耳机孔。Orin 上先构建并启动播放器，再在 G9H 上运行应用：

```sh
cmake --build build -j2
adb -s 0123459876 forward --no-rebind tcp:19090 tcp:19090
./build/musicsync-audio-player
```

```sh
cd /data/musicsync
./musicsync --audio
```

电脑音频的连接方式和限制见[电脑音频说明](NETWORK_AUDIO.md)。
