# G9H MusicSync

MusicSync 0.8.0是面向G9H A核Linux的C++14程序。`--analyze`只生成歌曲曲线；不带参数进入交互模式，连接两条本地Socket，按曲线发送电机和灯光数据并接收控制命令。`--audio`是额外选项，声音交给Orin或Ubuntu电脑播放。

## 运行方式

在板端可写目录运行离线分析：

```sh
cd /data/musicsync
./musicsync --analyze
```

程序扫描`music/`内的WAV、MP3和FLAC，按歌曲分别写CSV和SVG到`results/`。此模式不连接Socket、不播放声音。

交互运行前，同事的转发进程先在G9H A核监听这两个路径：

```text
/tmp/musicsync-data.sock     对端接收电机任务01和灯光任务02
/tmp/musicsync-control.sock  对端发送控制任务03
```

随后启动客户端：

```sh
cd /data/musicsync
./musicsync
```

应用会连接两个Socket并加载曲库首曲。终端命令和控制Socket收到的`0x701`命令都能开始、暂停、恢复、停止、切歌、调强度和换颜色。两条连接的字节定义见[Socket交接说明](docs/SOCKET_QUICKSTART.md)。

源代码仓库和交接压缩包不含歌曲文件。部署前请把有权使用的WAV、MP3或FLAC放入`music/`，再上传到板端曲库目录。

可选电脑播放只需在板端命令后加`--audio`，并启动电脑播放器；操作步骤见[电脑音频说明](docs/NETWORK_AUDIO.md)。默认交互不播放声音。

## 构建和部署

在Orin工程目录使用芯驰Linaro GCC 7.3.1交叉编译，再用ADB上传程序和曲库：

```sh
export QEMU_LD_PREFIX="$PWD/.cache/x86-root"
export G9H_TOOLCHAIN_ROOT="$PWD/.cache/toolchains/gcc-linaro-7.3.1-2018.05-x86_64-aarch64-linux-gnu"
sh tools/build_g9h.sh
sh tools/deploy_adb.sh 0123459876
```

板端曲线可用`adb pull`拉回Orin，再用`tools/plot_curves.py`生成PNG；具体命令见[命令入口](docs/COMMANDS.md)。

## 实现边界

- 板端依赖miniaudio和KissFFT；交互使用终端；本地通信使用Linux `AF_UNIX/SOCK_STREAM`，不另加Socket库。
- 一个Socket只发电机和灯光记录，另一个只接收控制命令。应用是客户端，对端负责创建并监听两个服务端Socket。
- AF_UNIX只在同一Linux内核的进程间传数据，不会自动跨核，也不发送物理CAN。跨核转发和R核CAN FD扩展帧/BRS发送由同事实现。
- G9H镜像没有可用耳机声卡；声音播放只能选择可选电脑音频。A核也没有启用SocketCAN。
- 原Python源码未提供，部分乐句和情感处理按用户总结重实现，当前无法证明输出与原程序逐点相同。

项目结构、依赖、功能覆盖和当前验收情况分别见`docs/PROJECT_LAYOUT.md`、`docs/DEPENDENCIES.md`、`docs/COVERAGE.md`和`docs/VERIFICATION.md`。
