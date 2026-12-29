# MusicSync 双 VSOCK 协议

MusicSync 是客户端；对端先监听两个端口，MusicSync 启动后连接。两条连接的目标 CID 固定为 `2`，在 `include/musicsync/app.h` 的 `kVsockPeerCid` 定义。

## 两条连接

| 端口 | 数据方向 | 内容 |
|---:|---|---|
| `9999` | MusicSync → 对端 | 电机任务 `01`、灯光任务 `02` |
| `10000` | 对端 → MusicSync | 控制任务 `03` |

两边都用 `AF_VSOCK`、`SOCK_STREAM`。对端要在 CID `2` 上监听这两个端口。`--analyze` 是离线分析，不会连接 Socket；交互运行会连接两条 Socket。

## 记录格式

每条记录都由三部分组成：

```text
任务号 1字节 | CAN ID 4字节，小端 | CAN数据，固定长度
```

没有长度字段、确认包或额外消息头。`SOCK_STREAM` 不保留记录边界：一次 `recv()` 可能只拿到半条记录，也可能拿到多条。接收方先看任务号，再按下表读够固定总长度。

| 任务 | 记录总长 | CAN ID字节 | CAN数据长度 | 用途 |
|---:|---:|---|---:|---|
| `01` | 15字节 | `00 07 00 80` | 10字节 | 电机，CAN ID `0x700` |
| `02` | 13字节 | `03 07 00 80` | 8字节 | 灯光，CAN ID `0x703` |
| `03` | 6字节 | `01 07 00 80` | 1字节 | 控制，CAN ID `0x701` |

三类记录对应的都是 **CAN FD 扩展帧，BRS 开启**：`0x700` 电机、`0x703` 灯光、`0x701` 控制。CAN ID 四字节里包含扩展帧标记 `0x80000000`，实际 CAN ID 是 `0x700`、`0x703`、`0x701`。BRS 是固定协议约定，不单独占 Socket 字节；这套记录也不是 Linux `canfd_frame` 结构体。对端按记录内容和方向组装或识别 CAN FD 帧。Socket 收到数据只表示应用间传输成功，不表示 CAN 已经发出或设备已动作。

### 任务 `01`：电机，15字节

记录偏移从 0 开始。多字节数值都是小端。

| 偏移 | 长度 | 内容 |
|---:|---:|---|
| 0 | 1 | 任务号，固定 `01` |
| 1 | 4 | CAN ID，固定 `00 07 00 80` |
| 5 | 1 | 低4位状态：`0`停止、`1`运行、`2`暂停、`3`恢复、`4`切歌过渡；bit4 为位置模式，0 表示速度模式、1 表示位置模式 |
| 6 | 1 | 方向：bit0 水平、bit4 垂直；0 负向或零速，1 正向 |
| 7 | 2 | 水平速度，int16，单位 RPM |
| 9 | 2 | 垂直速度，int16，单位 RPM |
| 11 | 2 | 水平位置，uint16，单位霍尔 counts |
| 13 | 2 | 垂直位置，uint16，单位霍尔 counts |

### 任务 `02`：灯光，13字节

| 偏移 | 长度 | 内容 |
|---:|---:|---|
| 0 | 1 | 任务号，固定 `02` |
| 1 | 4 | CAN ID，固定 `03 07 00 80` |
| 5 | 1 | 状态：`0`启动或恢复、`1`运行数据、`2`停止或暂停或切歌 |
| 6 | 1 | 红色占空比，0–100 |
| 7 | 1 | 绿色占空比，0–100 |
| 8 | 1 | 蓝色占空比，0–100 |
| 9 | 1 | 节拍标志，0或1 |
| 10 | 3 | 保留，固定为 `00 00 00` |

### 任务 `03`：控制，6字节

| 偏移 | 长度 | 内容 |
|---:|---:|---|
| 0 | 1 | 任务号，固定 `03` |
| 1 | 4 | CAN ID，固定 `01 07 00 80` |
| 5 | 1 | 命令码 |

| 命令码 | 动作 |
|---:|---|
| `00` | 停止 |
| `01` | 开始；如果当前暂停则恢复 |
| `02` | 上一首并开始 |
| `03` | 下一首并开始 |
| `04` | 暂停 |
| `05` | 恢复 |
| `06` / `07` | 强度增加 / 减少 0.1 |
| `08` / `09` | 切换下一种 / 上一种颜色 |

例如，任务 `03` 的“开始”完整记录是：

```text
03 01 07 00 80 01
```

## 对端程序需要实现什么

对端服务在 CID `2` 提供两个监听端口：`9999` 和 `10000`。应用启动前两个端口都要已经监听，MusicSync 会以客户端身份分别连接它们。

MusicSync 启动时各连接一次；任一端口未监听或连接断开，应用会报错退出，不会自动重连。排查或重启对端服务后，再重新启动 MusicSync。

- `9999`：对端从连接中读取 MusicSync 发来的记录。任务 `01` 和 `02` 分别对应 CAN ID `0x700`、`0x703` 的 CAN FD 扩展帧，BRS 开启；对端通过跨核接口交给 R 核发送。电机记录里的 CAN data 是 10 字节；CAN FD 线上若接口要求合法 DLC，补两个 `00` 到 12 字节。
- `10000`：对端把 `0x701` 控制帧的命令交给 MusicSync。任务 `03` 对应的也是 CAN FD 扩展帧、BRS 开启；对端从 CAN 接收路径取出 1 字节命令码，按 6 字节记录发给应用。MusicSync消费该命令，不会把它再次转发到物理 CAN。

两条连接都使用 `SOCK_STREAM`，不能把一次 `recv()` 当成一条记录。数据端口收到任务 `01` 后总共读满 15 字节，收到 `02` 后总共读满 13 字节；控制端口每个命令总共 6 字节。对端可以一次发送一条记录，也可以连续发送多条，只要按固定长度拆分即可。

MusicSync 不会为对端回 ACK。它终端上的 `[SOCKET data TX]` 表示记录已写入本机 VSOCK 连接；不表示对端完成解析、R 核已收到或物理 CAN 已发出。对端要单独记录解析结果和 CAN 发送结果，方便两边对照。

## 编译、推送和启动

以下命令在 Orin 工程根目录运行。芯驰 Linaro GCC 7.3.1、CMake 和 QEMU 用户态工具环境需要事先准备好；交叉编译文件由仓库里的 `tools/build_g9h.sh` 生成。

```sh
export QEMU_LD_PREFIX="$PWD/.cache/x86-root"
export G9H_TOOLCHAIN_ROOT="$PWD/.cache/toolchains/gcc-linaro-7.3.1-2018.05-x86_64_aarch64-linux-gnu"
sh tools/build_g9h.sh
file build-g9h/musicsync
QEMU_LD_PREFIX="$PWD/.cache/x86-root" qemu-aarch64-static build-g9h/musicsync --version
```

确认 ADB 已识别 G9H 后，只推送程序并赋予执行权限：

```sh
adb devices
adb -s 0123459876 push build-g9h/musicsync /data/musicsync/musicsync
adb -s 0123459876 shell chmod 755 /data/musicsync/musicsync
adb -s 0123459876 shell '/data/musicsync/musicsync --version'
```

MusicSync 启动时会从 `/data/musicsync/music/` 选第一首歌；板端这个目录至少要有一个 WAV、MP3 或 FLAC 文件。歌曲不包含在交接包里，需要时单独推送有权使用的音频文件：

```sh
adb -s 0123459876 push /path/to/song.mp3 /data/musicsync/music/
```

运行前，先启动 CID `2` 上的对端监听程序，再在 G9H 上启动 MusicSync：

```sh
adb -s 0123459876 shell
cd /data/musicsync
./musicsync
```

终端输入 `play` 开始；`pause`、`resume`、`stop`、`prev`、`next`、`intensity 0..3` 和 `color spectrum|warm|cool|aurora` 可控制播放。对端也可以在端口 `10000` 发任务 `03` 控制。离线分析用 `./musicsync --analyze`，它不连接 VSOCK。

## 联调顺序和当前限制

1. 对端先确认两个端口都在 CID `2` 监听；MusicSync 启动后应成功连接两条 VSOCK。
2. 在 MusicSync 输入 `play`，检查对端在 `9999` 收到任务 `01`、`02` 记录，长度分别为 15、13 字节。
3. 对端发 `03 01 07 00 80 01` 到 `10000`，MusicSync 应开始播放；再用命令码 `04` 检查暂停、`05` 检查恢复。
4. 对端确认三类记录都按 CAN FD 扩展帧、BRS 开启处理：`01/02` 交给 R 核发送，`03` 从 CAN 接收路径送到 MusicSync 控制状态机，不再由 MusicSync发回 CAN。
5. 对照 MusicSync 的 `[SOCKET data TX]` 和对端的 CAN 发送日志。最终还要用 R 核 CAN 发送结果或执行器行为验收，不能只凭 A 核日志判断 CAN 成功。

当前检查过的 G9H 和 Orin 内核创建 `AF_VSOCK` 都返回 `EAFNOSUPPORT`。所以交叉编译和程序启动成功，不代表当前镜像能够连接对端；要完成上述联调，运行镜像必须提供 VSOCK 支持及对应域间传输。

`ENABLE_SOCKET_IO` 默认打开。电脑音频是额外功能，只有 `--audio` 才启用，与这两条业务 VSOCK 无关。
