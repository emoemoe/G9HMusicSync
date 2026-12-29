# Python功能覆盖与差异

实现依据用户提供的 Gateway 和 RGB 技术总结。原 Python 源码不可取得；乐句和情感算法由用户授权自行设计，因此不能声称 C++ 输出与原 Python 逐点相同。

| 功能 | C++实现 | 当前边界 |
|---|---|---|
| WAV/MP3/FLAC解码 | miniaudio 静态解码为 44.1kHz 单声道 PCM | 不需要声卡驱动 |
| 音频特征 | 10ms分帧、RMS、2048点FFT、32频带、onset和节拍 | 未与原Python中间数组逐点对照 |
| 乐句和情感 | RMS/onset分段和平滑响度包络 | 原始公式不可取得 |
| 电机目标 | 按乐句、节拍和强度生成RPM与霍尔counts位置 | 强度0到3，默认0.9 |
| RGB占空比 | 四种颜色模式、饱和度模式表、节拍pulse和EMA | 细节见`RGB_ALGORITHM.md` |
| 离线曲线 | 导出motor/rgb/features/bands/waveform CSV、SVG和分析文本 | `--analyze`不连接Socket |
| 曲库控制 | 扫描`music/`；上一首、下一首切换后开始 | 无需歌曲路径参数 |
| 终端控制 | play/pause/resume/stop/prev/next/intensity/color/status/help/quit | 和0x701共用状态机 |
| 电机任务01 | CAN FD扩展帧，BRS开启；CAN ID 0x700，10字节data，记录共15字节 | 经VSOCK数据端口交给对端，由R核发送 |
| 灯光任务02 | CAN FD扩展帧，BRS开启；CAN ID 0x703，8字节data，记录共13字节 | 经VSOCK数据端口交给对端，由R核发送 |
| 控制任务03 | CAN FD扩展帧，BRS开启；CAN ID 0x701，1字节命令，记录共6字节 | 对端从CAN接收路径交给VSOCK控制端口，应用消费 |
| 电脑音频 | 显式`--audio`时经独立TCP送到Orin/Ubuntu | 默认关闭；G9H耳机孔未启用 |
| CAN和跨核 | 约定了应用记录内容和方向 | VSOCK、跨核转发、物理CAN均未由当前应用验收 |

`tests/vsock_cli.py`检查帮助、固定CID和端口信息。当前 Orin 与 G9H 内核都返回 `EAFNOSUPPORT`，无法做 VSOCK 端到端测试。CLI 检查和交叉编译通过不代表对端收到数据、R核发出CAN或执行器动作。
