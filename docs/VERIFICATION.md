# 当前验收结果

当前源码版本为 MusicSync 0.9.0。交互模式固定连接对端 CID `2`：数据端口 `9999` 发送任务 `01/02`，控制端口 `10000` 接收任务 `03`。三类记录分别对应 CAN ID `0x700`、`0x703`、`0x701` 的 CAN FD 扩展帧，BRS 开启；`--analyze` 不连接 Socket。

## 本地与交叉构建

- Orin 原生构建：`cmake --build build -j2`通过。
- 命令行检查：`python3 tests/vsock_cli.py build/musicsync`通过，确认帮助没有CID设置项、命令行不能改CID，版本报告对端CID `2`和端口`9999/10000`。
- 芯驰 Linaro GCC 7.3.1 交叉构建：`sh tools/build_g9h.sh`通过；`file`确认AArch64静态ELF，`readelf -d`确认没有动态段；QEMU运行`--version`通过。
- 交叉产物留档：`build-g9h/musicsync-g9h-0.9.0`，SHA-256为`3fb0bbae7adf0e37ba870eacbd6921f3e194c2abb1e308292cad852fe4eed685`。

## VSOCK和板端

已知 G9H 和 Orin 内核创建 `AF_VSOCK` 时返回 `EAFNOSUPPORT`。因此当前没有 VSOCK 收发或对端集成测试结果。即使构建和版本命令通过，也不能说跨域通信、R核CAN或执行器动作通过。

本轮已推送程序到`/data/musicsync/musicsync`并设为`755`；板端哈希与范围见[板端变更清单](BOARD_CHANGES.md)。板端`--version`已报告0.9.0和CID `2`。由于G9H仍不支持`AF_VSOCK`，没有启动交互模式，链路未验收。MusicSync只传应用记录；它不做A核到R核转发，也不直接发送物理CAN。
