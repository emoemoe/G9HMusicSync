# G9H MusicSync

MusicSync 0.9.0 是面向 G9H A 核 Linux 的 C++14 程序。`--analyze`只分析曲库并生成 CSV/SVG；不带参数进入交互模式，连接两条 VSOCK，按曲线发送电机和灯光记录并接收控制命令。`--audio`是额外选项，声音交给 Orin 或 Ubuntu 电脑播放。

## 运行

板端离线分析不打开 Socket：

```sh
cd /data/musicsync
./musicsync --analyze
```

曲库在`music/`，分析结果写入`results/<歌曲名>/`。运行后可用 ADB 拉回 CSV/SVG。

交互运行时，同事的 VSOCK 服务端要先监听两个端口：数据端口`9999`接收电机和灯光记录，控制端口`10000`向应用发送命令。MusicSync 固定连接对端 CID `2`：

```sh
cd /data/musicsync
./musicsync
```

CID 只在`include/musicsync/app.h`定义一次；需要修改目标域时改`kVsockPeerCid`并重新编译。两条连接建立后，终端命令或`0x701`控制命令都能开始、暂停、恢复、停止、切歌、调强度和换颜色。逐字节约定见唯一的[Socket交接说明](docs/SOCKET_QUICKSTART.md)。

源代码仓库和交接包不含歌曲文件。部署前把有权使用的 WAV、MP3 或 FLAC 放进`music/`。

只有显式添加`--audio`才会把声音发给电脑；默认交互不播放声音。步骤见[电脑音频说明](docs/NETWORK_AUDIO.md)。

## 构建

在 Orin 上用芯驰 Linaro GCC 7.3.1 交叉编译：

```sh
export QEMU_LD_PREFIX="$PWD/.cache/x86-root"
export G9H_TOOLCHAIN_ROOT="$PWD/.cache/toolchains/gcc-linaro-7.3.1-2018.05-x86_64_aarch64-linux-gnu"
sh tools/build_g9h.sh
```

交叉编译产物保存在`build-g9h/musicsync-g9h-0.9.0`。需要部署完整曲库时可执行`sh tools/deploy_adb.sh 0123459876`；该脚本会写入板端应用目录和曲库。

## 边界

- 程序使用 Linux `AF_VSOCK/SOCK_STREAM`，不需要额外 Socket 库；对端 CID 固定为`2`，数据端口`9999`，控制端口`10000`。
- VSOCK 需要 G9H 内核和平台提供相应支持。当前已检查的 G9H 镜像和 Orin 内核创建`AF_VSOCK` socket 都返回`EAFNOSUPPORT`，所以本轮只能完成代码和交叉编译验证，不能声称 VSOCK 链路已通过。
- 三类记录都对应 CAN FD 扩展帧且 BRS 开启：`0x700`电机和`0x703`灯光由对端转发到 R 核发送，`0x701`控制帧由对端送入应用。本程序不实现服务端、不做 A 核到 R 核转发，也不发送物理 CAN；详细方向和字节格式见[Socket交接说明](docs/SOCKET_QUICKSTART.md)。
- G9H 当前镜像没有可用耳机声卡；A 核也没有启用 SocketCAN。
- 原 Python 源码未提供，部分乐句和情感处理按用户总结重实现，尚不能证明输出与原程序逐点相同。

项目结构、依赖、功能覆盖和当前验收情况见`docs/PROJECT_LAYOUT.md`、`docs/DEPENDENCIES.md`、`docs/COVERAGE.md`和`docs/VERIFICATION.md`。
