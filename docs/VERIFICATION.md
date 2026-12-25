# 当前验收结果

当前工作区版本为MusicSync 0.8.0，交互业务通信使用data和control两条AF_UNIX/SOCK_STREAM连接。`--analyze`仍不打开Socket。

## 构建

- Orin原生构建命令`cmake --build build -j2`通过；`./build/musicsync --version`输出`MusicSync 0.8.0 UI=1 SOCKET_IO=1`。
- 芯驰Linaro GCC 7.3.1交叉构建`sh tools/build_g9h.sh`通过。`file`确认产物为AArch64静态ELF，`readelf -d`没有动态段；用`qemu-aarch64-static build-g9h/musicsync --version`确认可启动并打印0.8.0。
- [Socket交接说明](SOCKET_QUICKSTART.md)中的C++对端示例使用Orin系统GCC编译通过。

## 双Socket进程间测试

运行`python3 tests/two_socket_ipc.py build/musicsync`通过。测试生成独立的一秒WAV，不依赖曲库文件；它启动两个Unix Socket监听端点，等应用加载完成后在control连接上把开始命令`03 01 07 00 80 01`拆成两次发送。

data连接收到电机记录`01 00 07 00 80 01 00 00 00 00 00 D0 07 DC 05`（15字节）及灯光记录`02 03 07 00 80 00 00 00 00 00 00 00 00`（13字节）。应用终端确认收到`0x701`开始命令；控制连接没有收到电机或灯光记录。日志显示独立的data TX/control RX方向和完整扩展CAN ID。

## G9H部署和功能边界

本轮通过 ADB 将 `build-g9h/musicsync` 写入 `/data/musicsync/musicsync` 并执行 `chmod 755`。板端 `--version` 输出 `MusicSync 0.8.0 UI=1 SOCKET_IO=1`。板端与本地构建文件 SHA-256 均为 `d9c18040562cefa13639ed400b59896a3fd23ddd00c60800f0111091a79a61c0`。本轮没有修改音乐、配置、分析结果或系统文件。

本轮未在 G9H 启动对端 Socket 服务，也未启动交互模式；因此只验收了部署、可执行权限和版本启动，未验收板端 IPC。MusicSync 的业务约定是两条 AF_UNIX/SOCK_STREAM 连接：数据连接发送任务 `01/02`，控制连接接收任务 `03`。

AF_UNIX本机测试只证明同一Linux内两个进程能按测试协议传输记录，不证明G9H板端IPC、A核到R核转发、R核物理CAN、CAN ACK或电机/灯光动作。G9H声音子系统仍未启用；可选电脑音频独立于业务Socket。
