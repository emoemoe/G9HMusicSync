# G9H A核Linux状态

设备ADB序列号：`0123459876`。应用部署目录为可写目录`/data/musicsync/`；`/app`属于只读根分区。

| 项目 | 已知板端情况 | 当前应用处理 |
|---|---|---|
| 应用程序 | MusicSync 0.9.0；AArch64静态可执行文件，权限`755`，`--version`可运行 | 固定连接对端CID `2`；SHA-256和本次写入范围见`BOARD_CHANGES.md` |
| 音频输出 | `CONFIG_SOUND`未启用；没有`/dev/snd`和ALSA设备；音频codec/I2S设备树节点为disabled | G9H不从耳机孔播放；显式`--audio`时把PCM交给电脑 |
| 音频解析 | 应用内静态miniaudio解码 | 解码不依赖声卡 |
| 图形显示 | 有DRM/FB内核配置，但没有`/dev/fb0`或`/dev/dri/card*` | 使用终端/串口交互 |
| SocketCAN | 内核未启用`CONFIG_CAN` | 应用不直接发物理CAN |
| AF_VSOCK | 板端`socket(40, SOCK_STREAM, 0)`返回`EAFNOSUPPORT`（errno 97）；未发现VSOCK模块、设备节点或内核配置导出 | 当前镜像无法运行本次VSOCK客户端 |
| RPMsg | 曾检查到`/dev/rpmsg*`及控制节点 | MusicSync不直接使用RPMsg；R核转发由同事实现 |

## 当前通信约定

MusicSync使用两条`AF_VSOCK/SOCK_STREAM`连接，目标CID固定为`2`，定义在`include/musicsync/app.h`。数据端口`9999`只发送电机任务`01`和灯光任务`02`；控制端口`10000`只接收控制任务`03`。三类记录分别对应`0x700/0x703/0x701` CAN FD扩展帧且BRS开启；两个端口共用同一CID。记录字节见[Socket交接说明](SOCKET_QUICKSTART.md)。

板端已更新为0.9.0，但当前镜像的地址族探测返回`EAFNOSUPPORT`，所以应用还不能连接VSOCK对端。此次更新只覆盖程序文件并设置权限，没有运行交互模式、监听端口或留下Socket。

VSOCK应用记录不等于R核已收到或物理CAN已发出。对端跨核转发和R核CAN发送仍需同事实现与验收。

## 系统限制

当前镜像不能从耳机孔播放声音，原因是声音子系统、codec驱动和设备树音频路由未启用；现有证据不能说明耳机硬件损坏。启用板端播放需要芯驰BSP提供ASoC、I2S、codec和设备树配置。

当前没有可用显示设备节点；仅添加GUI库不会提供显示驱动。应用继续使用终端交互。
