# 命令入口

程序有两种运行方式：`--analyze`离线生成曲线；不带参数进入交互运行。交互模式始终连接两个本地Socket，`--audio`只额外开启电脑声音播放。`--help`和`--version`只显示信息，不连接Socket。

## 离线分析

板端曲库放在`/data/musicsync/music/`。在Orin终端进入板端后运行：

```sh
adb -s 0123459876 shell
cd /data/musicsync
./musicsync --analyze
exit
```

每首歌的CSV、SVG和分析文本写到`results/<歌曲名>/`。此命令不连接Socket、不发送控制记录、不播放声音。

把结果拉回Orin并绘制PNG：

```sh
mkdir -p results/g9h-board
adb -s 0123459876 pull /data/musicsync/results/. results/g9h-board/
python3 tools/plot_curves.py --input-dir results/g9h-board/whiplash
```

PNG、SVG和`curve_summary.json`保存在`results/g9h-board/whiplash/`。

## 交互运行

同事的转发进程先创建并监听下面两个Unix域Socket，再启动MusicSync：

| 路径 | 方向 | 内容 |
|---|---|---|
| `/tmp/musicsync-data.sock` | MusicSync发送、对端接收 | 任务`01`电机和任务`02`灯光 |
| `/tmp/musicsync-control.sock` | 对端发送、MusicSync接收 | 任务`03`控制命令 |

板端启动命令：

```sh
cd /data/musicsync
./musicsync
```

应用加载`music/`内文件名排序后的第一首歌，但不会自动开始。终端输入`play`或控制Socket收到任务`03`、CAN ID`0x80000701`、命令码`01`后开始。

| 终端命令 | 作用 |
|---|---|
| `play` | 开始当前歌曲；暂停时恢复 |
| `pause` | 暂停曲线发送 |
| `resume` | 恢复曲线发送 |
| `stop` | 停止当前歌曲，Socket保持连接 |
| `prev` | 切换到上一首并开始 |
| `next` | 切换到下一首并开始 |
| `intensity 0..3` | 设置电机强度，默认`0.9` |
| `color spectrum\|warm\|cool\|aurora` | 设置灯光颜色模式 |
| `status` | 查看当前歌曲、状态、强度、颜色和曲线值 |
| `help` | 显示命令说明 |
| `quit` | 停止并退出，关闭两个Socket |

终端日志将电机/灯光记录显示为`[SOCKET data TX]`，接收的控制记录显示为`[SOCKET control RX]`。数据任务按类型每100ms最多打印一条普通运行帧，状态变化帧完整打印。CAN ID、每个字节的位置和命令码见[Socket交接说明](SOCKET_QUICKSTART.md)。

## 完整命令行入口

| 命令 | 作用 | Socket状态 |
|---|---|---|
| `./musicsync --analyze` | 扫描曲库并导出CSV/SVG | 不打开Socket |
| `./musicsync` | 默认曲库交互运行 | 连接data和control两个Socket |
| `./musicsync --audio` | 交互运行并额外等待电脑播放器 | 两个业务Socket + TCP 19090 |
| `./musicsync --help` | 显示帮助 | 不打开Socket |
| `./musicsync --version` | 显示版本和编译开关 | 不打开Socket |

歌曲由`music/`管理，不需要在启动命令中传路径。

## Orin构建、交叉编译和ADB部署

Orin本机构建：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
```

本机Socket进程间测试：

```sh
python3 tests/two_socket_ipc.py build/musicsync
```

芯驰Linaro GCC 7.3.1交叉编译并上传：

```sh
export QEMU_LD_PREFIX="$PWD/.cache/x86-root"
export G9H_TOOLCHAIN_ROOT="$PWD/.cache/toolchains/gcc-linaro-7.3.1-2018.05-x86_64-aarch64-linux-gnu"
sh tools/build_g9h.sh
sh tools/deploy_adb.sh 0123459876
adb -s 0123459876 shell /data/musicsync/musicsync --version
```

交互启动前必须先由对端监听两个业务Socket。部署前要把有权使用的WAV、MP3或FLAC放入本地`music/`；仓库和交接包不包含歌曲文件。部署脚本上传应用和当前曲库，不改系统分区。

## 可选电脑音频

默认交互不会启用声音。需要播放时，业务对端仍要监听两个Socket，然后板端运行：

```sh
cd /data/musicsync
./musicsync --audio
```

Orin完成播放器构建并连接ADB转发：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
adb -s 0123459876 forward --no-rebind tcp:19090 tcp:19090
./build/musicsync-audio-player
```

使用`play`开始播放；退出后移除ADB转发：

```sh
adb -s 0123459876 forward --remove tcp:19090
```

电脑音频不经过业务Socket，也不改变任务`01/02/03`记录。更多说明见[电脑音频](NETWORK_AUDIO.md)。
