# 代码阅读指南

第一方源码和脚本使用中文注释，说明模块责任、单位、线程边界和记录格式。第三方上游文件保持原样。改应用行为或命令后，同步更新相关项目文档和验收结果；具体约束见根目录`AGENTS.md`。

## 建议阅读顺序

| 文件 | 阅读重点 |
|---|---|
| `include/musicsync/app.h` | 分析帧、参数、固定对端CID、Player和Outputs接口 |
| `include/musicsync/wire.h` | 任务号、CAN ID、固定长度和小端字节辅助函数 |
| `src/main.cpp` | `--analyze`、交互模式、曲库扫描和终端命令 |
| `src/analysis.cpp` | 解码、重采样、RMS/FFT/节拍和电机轨迹 |
| `src/rgb.cpp` | 颜色模式、亮度和RGB占空比 |
| `src/player.cpp` | 曲线定时发送、暂停/恢复/切歌及0x701映射 |
| `src/protocol.cpp` | 三类记录的任务号、CAN ID和payload编码 |
| `src/transport.cpp` | 两条VSOCK连接、固定CID/端口和报文日志 |
| `src/export.cpp` | CSV、SVG和分析文本导出 |
| `tests/vsock_cli.py` | 固定CID与命令行帮助检查 |
| `CMakeLists.txt`、`cmake/` | 静态依赖、AArch64工具链和编译开关 |

## 需要记住的行为

- `--analyze`不创建Player、不访问VSOCK；无参数交互启动时连接对端CID `2`的端口`9999`和`10000`。CID统一在`app.h`的`kVsockPeerCid`修改，没有运行时CID参数。
- 数据端口`9999`只发任务`01`电机和`02`灯光记录；控制端口`10000`只收任务`03`命令。MusicSync是客户端，对端必须先监听。
- `SOCK_STREAM`没有记录边界：任务`01/02/03`总长度是15/13/6字节。读端根据任务号读取固定剩余字节数，并处理一条记录分多次`recv()`的情况。
- `0x700`、`0x703`、`0x701`三类记录都对应CAN FD扩展帧且BRS开启。CAN ID字段包含扩展帧标志，传输字节为小端；Socket记录不是Linux `canfd_frame`，也没有独立BRS字节。对端提取ID和payload后负责R核CAN FD/BRS收发；`0x701`控制命令送入应用，不由应用转发回CAN。
- `[SOCKET data TX]`和`[SOCKET control RX]`是应用记录日志，不表示R核确认、CAN ACK或执行器反馈。
- 当前对端CID固定为`2`，数据和控制连接共用该CID；端口固定为`9999/10000`。
- 当前已检查的G9H和Orin内核均不支持创建`AF_VSOCK` socket；CLI和编译通过不代表端到端链路通过。
- 默认运行曲线时间线，不启用声音；只有`--audio`才把PCM交给电脑。板端不依赖ALSA声卡。
- RPM、霍尔counts和RGB占空比是目标值，不是执行器实测反馈。强度范围0到3，默认0.9。
- `tools/plot_curves.py`在Orin上读取ADB拉回的CSV生成PNG；G9H不运行该脚本。

逐字节协议和对端工作约定见[Socket交接说明](SOCKET_QUICKSTART.md)，完整入口见[命令文档](COMMANDS.md)。
