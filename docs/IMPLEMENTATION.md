# 当前实现结构

程序有两类工作入口：`--analyze`扫描曲库并导出；无参数进入交互运行。交互模式连接独立的数据Socket和控制Socket，加载默认曲目后等待终端或`0x701`命令。`--audio`才额外启用电脑TCP播放，G9H不打开本地声卡。

```text
music/*.wav|*.mp3|*.flac
             │
             ▼
       analysis.cpp ──► 10ms帧：电机目标、32频带、节拍、RGB
             │                                  │
      --analyze │                                  ▼ 无参数交互
             ▼                              player.cpp
         export.cpp                  终端命令 + 0x701状态机
       每首歌的CSV/SVG                       │
                                             ▼
                                      protocol.cpp
                           任务号 + CAN ID + 固定长度CAN data
                                             │
                                             ▼
                                      transport.cpp
                            data socket：发送任务01/02
                            control socket：接收任务03
```

## 模块职责

- `analysis.cpp`和`rgb.cpp`解码歌曲并生成10ms特征、电机曲线和RGB占空比，不操作Socket或声卡。乐句和情感算法按用户总结重实现，原Python输出未逐点对照。
- `export.cpp`把离线曲线写入`results/<歌曲名>/`。只有`--analyze`写CSV/SVG；交互切歌不导出分析目录。
- `player.cpp`按歌曲时间发送曲线；终端命令和`0x701`遥控共用状态函数。上一首、下一首切换后自动开始。
- `protocol.cpp`编码1字节任务号、4字节小端扩展CAN ID和原有CAN data。
- `transport.cpp`连接两个固定AF_UNIX路径。`/tmp/musicsync-data.sock`只发送任务`01/02`；`/tmp/musicsync-control.sock`只接收任务`03`。两条连接的记录日志分开显示。
- `ENABLE_UI`控制终端交互编译；`ENABLE_SOCKET_IO`控制两条业务Socket编译，默认都开启。没有板端声卡开关。
- 板端输出CSV/SVG；Orin的`tools/plot_curves.py`把ADB拉回的CSV绘成PNG。

每条记录包含任务号、4字节小端CAN ID和固定长度payload。任务`01/02/03`记录分别为15/13/6字节，没有长度、序号、时间戳字段。AF_UNIX只传同一Linux内核内的进程数据，不自动跨核或发送CAN。R核转发与物理CAN由同事实现。

完整协议和服务端示例见[Socket交接说明](SOCKET_QUICKSTART.md)。目录职责见[项目结构](PROJECT_LAYOUT.md)，实现范围见[功能覆盖](COVERAGE.md)。

## 可选电脑音频

只有`--audio`才启动`src/network_audio.cpp`的TCP 19090连接，把歌曲PCM交给Orin或Ubuntu播放器。默认交互不创建音频对象。播放器缓存好整曲PCM后才能开始；音频流不经过两个业务Socket。电脑输出延迟没有硬件回授校正，不承诺物理音频与电机的精确同步。操作和限制见[电脑音频](NETWORK_AUDIO.md)。
