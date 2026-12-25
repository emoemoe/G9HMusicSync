# 代码阅读指南

第一方源码和脚本使用中文注释，说明模块责任、单位、线程边界和记录格式。第三方上游文件保持原样。改应用行为或命令后，同步更新相关项目文档和验收结果；具体约束见根目录`AGENTS.md`。

## 建议阅读顺序

| 文件 | 阅读重点 |
|---|---|
| `include/musicsync/app.h` | 分析帧、参数、Player和Outputs接口 |
| `include/musicsync/wire.h` | 任务号、CAN ID、固定长度和小端字节辅助函数 |
| `src/main.cpp` | `--analyze`、交互模式、曲库扫描和终端命令 |
| `src/analysis.cpp` | 解码、重采样、RMS/FFT/节拍和电机轨迹 |
| `src/rgb.cpp` | 颜色模式、亮度和RGB占空比 |
| `src/player.cpp` | 曲线定时发送、暂停/恢复/切歌及0x701映射 |
| `src/protocol.cpp` | 三类记录的任务号、CAN ID和payload编码 |
| `src/transport.cpp` | data发送连接、control接收连接和终端报文日志 |
| `src/export.cpp` | CSV、SVG和分析文本导出 |
| `tests/two_socket_ipc.py` | 本机双Socket端到端测试 |
| `CMakeLists.txt`、`cmake/` | 静态依赖、AArch64工具链和编译开关 |

## 需要记住的行为

- `--analyze`不创建Player、不访问Socket；无参数交互启动时连接`/tmp/musicsync-data.sock`和`/tmp/musicsync-control.sock`，加载首曲并等待开始命令。
- 数据Socket只发任务`01`电机和`02`灯光记录；控制Socket只收任务`03`命令。MusicSync是客户端，对端必须先绑定并监听两个地址。
- `SOCK_STREAM`没有记录边界：任务`01/02/03`总长度是15/13/6字节。读端根据任务号读取固定剩余字节数，并处理一次记录被拆成多次`recv()`的情况。
- CAN ID字段包含扩展帧标志，传输字节为小端；Socket记录不是Linux `canfd_frame`。跨核对端提取ID和payload后负责R核CAN FD扩展帧与BRS配置。
- `[SOCKET data TX]`和`[SOCKET control RX]`是Linux进程间日志，不表示R核确认、CAN ACK或执行器反馈。
- 默认播放是曲线时间线，不启用声音；只有`--audio`才把PCM交给电脑。板端不依赖ALSA声卡。
- RPM、霍尔counts和RGB占空比是目标值，不是执行器实测反馈。强度范围0到3，默认0.9。
- `tools/plot_curves.py`在Orin上读取ADB拉回的CSV生成PNG；G9H不运行该脚本。

逐字节协议和对端代码见[Socket交接说明](SOCKET_QUICKSTART.md)，完整入口见[命令文档](COMMANDS.md)。
