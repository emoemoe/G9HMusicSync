# G9H 板端修改清单

ADB 设备序列号：`0123459876`。应用目录：`/data/musicsync/`。

## 当前板端状态

| 路径 | 状态 |
|---|---|
| `/data/musicsync/musicsync` | MusicSync 0.8.0，AArch64 静态可执行文件，权限 `755` |
| `/data/musicsync/music/` | 板端歌曲目录；本轮未修改 |
| `/data/musicsync/results/` | 分析结果目录；本轮未修改 |

当前可执行文件 SHA-256：`d9c18040562cefa13639ed400b59896a3fd23ddd00c60800f0111091a79a61c0`。

## 本轮板端变更

- 将本地 `build-g9h/musicsync` 写入 `/data/musicsync/musicsync`，覆盖原有 0.7.0 程序。
- 对该文件执行 `chmod 755`。
- 板端 `--version` 输出 `MusicSync 0.8.0 UI=1 SOCKET_IO=1`；板端文件与本地文件 SHA-256 一致。
- 未改动歌曲、配置、分析结果或系统文件；未创建临时 Socket、启动交互进程或执行物理 CAN 测试。

本次只验证了程序文件部署和版本启动。板端 Socket 进程间通信及 A 核到 R 核转发尚未测试。

## 当前 Socket 约定

MusicSync 使用两条 `AF_UNIX/SOCK_STREAM` 连接：数据连接 `/tmp/musicsync-data.sock` 发送任务 `01` 电机和 `02` 灯光记录；控制连接 `/tmp/musicsync-control.sock` 接收任务 `03` 控制命令。MusicSync 是两条连接的客户端，对端创建并监听两个路径。板端尚未运行这两条连接的 IPC 验收。
