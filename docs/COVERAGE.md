# Python功能覆盖与差异

实现依据用户提供的Gateway和RGB技术总结。原Python源码不可取得；乐句和情感算法由用户授权自行设计，因此当前结果不能声称与Python输出逐点相同。

| 功能 | C++实现 | 当前边界 |
|---|---|---|
| WAV/MP3/FLAC解码 | miniaudio静态解码并转换为44.1kHz单声道PCM | 解析不需要声卡驱动 |
| 10ms音频特征 | 441样本分帧、RMS/噪声门限、2048 Hann STFT、32频带和onset | 未与原Python中间数组逐点对照 |
| 音乐类型、BPM和节拍 | 质心/ZCR/动态范围分类，spectral-flux自相关和节拍能量 | 独立算法实现，beat逐点一致性未验证 |
| 乐句和情感 | RMS/onset分段和平滑响度包络用于轨迹规划 | 原公式不可取得 |
| 电机目标 | 按乐句、节拍和强度生成RPM与霍尔counts位置 | 强度0..3，默认0.9；Socket字段见交接说明 |
| RGB占空比 | 四种颜色模式、饱和度模式表、节拍pulse和EMA | 目标饱和度使用模式表；细节见`RGB_ALGORITHM.md` |
| 离线曲线导出 | 每首歌导出motor/rgb/features/bands/waveform CSV、分析文本和SVG | `--analyze`不连接Socket；PNG由Orin脚本生成 |
| 曲库和切歌 | 扫描`music/`并按文件名排序；上一首/下一首并开始 | 不需要启动参数指定歌曲 |
| 终端控制 | play/pause/resume/stop/prev/next/intensity/color/status/help/quit | 与控制Socket命令共用状态机 |
| 电机0x700 | 10字节CAN data，任务`01`总计15字节 | 通过数据Socket交给对端，不发送物理CAN |
| 灯光0x703 | 8字节CAN data，任务`02`总计13字节 | 通过数据Socket交给对端，不发送物理CAN |
| 控制0x701 | 1字节命令，任务`03`总计6字节 | 从控制Socket接收 |
| 本机进程通信 | 两条AF_UNIX/SOCK_STREAM连接 | 一条只发任务`01/02`，一条只收任务`03`；MusicSync是客户端 |
| A核到R核、R核发CAN | 约定了记录字节和方向 | 跨核桥接及物理CAN由同事实现，尚未由本应用验证 |
| 可选电脑播放 | `--audio`经独立TCP传PCM给Orin/Ubuntu | 默认关闭；G9H耳机孔播放未启用 |
| 曲线回传和图片 | ADB拉CSV/SVG，Orin生成全曲/局部PNG | 文件位于板端`/data/musicsync/results/` |

本机双Socket集成测试由`tests/two_socket_ipc.py`覆盖：测试监听两个路径、向控制连接分段发送任务`03`，并从数据连接读取任务`01/02`完整记录。测试不代表A→R跨核、CAN控制器或真实执行器已验收。
