# G9H A 核 Linux 状态

设备 ADB 序列号：`0123459876`。应用部署目录为可写目录 `/data/musicsync/`；`/app` 属于只读根分区。

| 项目 | 已知板端情况 | 当前应用处理 |
|---|---|---|
| 应用程序 | 已部署 MusicSync 0.8.0；AArch64 静态可执行文件，`--version` 可运行 | SHA-256 与 Orin 构建产物一致，详见 [板端修改清单](BOARD_CHANGES.md) |
| 音频输出 | `CONFIG_SOUND` 未启用；没有 `/dev/snd` 和 ALSA 设备；音频 codec/I2S 设备树节点为 disabled | G9H 不从耳机孔播放；显式 `--audio` 时把 PCM 交给电脑 |
| 音频解析 | 应用内静态 miniaudio 解码 | 解码不依赖声卡 |
| 图形显示 | 有 DRM/FB 内核配置，但没有 `/dev/fb0` 或 `/dev/dri/card*` | 使用终端/串口交互 |
| SocketCAN | 内核未启用 `CONFIG_CAN` | 应用不直接发物理 CAN |
| AF_UNIX | Linux 内核支持 Unix 域 Socket | 本轮只验证二进制部署和启动版本；板端 IPC 未测试 |
| RPMsg | 曾检查到 `/dev/rpmsg*` 及控制节点 | MusicSync 不直接使用 RPMsg；R 核转发由同事实现 |

## Socket 状态

MusicSync 使用两条 AF_UNIX/SOCK_STREAM 连接：数据连接 `/tmp/musicsync-data.sock` 发送电机任务 `01` 和灯光任务 `02`；控制连接 `/tmp/musicsync-control.sock` 接收控制任务 `03`。MusicSync 是客户端，对端负责创建并监听两个路径。板端当前只验证了程序部署和版本启动，双 Socket IPC 尚未验收。

AF_UNIX 只连接同一 Linux 内核中的进程，不会自动传到 R 核。对端跨核转发和 R 核物理 CAN 发送不属于本轮板端验证范围。

## 系统限制

当前镜像不能从耳机孔播放声音，原因是声音子系统、codec 驱动和设备树音频路由未启用；现有证据不能说明耳机硬件损坏。启用板端播放需要芯驰 BSP 提供 ASoC、I2S、codec 和设备树配置。

当前没有可用显示设备节点；仅添加 GUI 库不会提供显示驱动。应用继续使用终端交互。
