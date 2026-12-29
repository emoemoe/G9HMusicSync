# 当前实现结构

程序有两个入口：`--analyze` 只生成曲线；无参数进入交互模式并连接两条 VSOCK。`--audio` 只额外开启电脑播放。目标 CID 固定为 `2`，在 `include/musicsync/app.h` 的 `kVsockPeerCid` 中定义。

```text
music/*.wav|*.mp3|*.flac
             │
             ▼
       analysis.cpp ──► 10ms帧：电机目标、32频带、节拍、RGB
             │                                  │
      --analyze │                                  ▼ 无参数交互
             ▼                              player.cpp
         export.cpp                  终端命令 + 0x701状态机
       CSV/SVG/文本                       │
                                             ▼
                                      protocol.cpp
                           任务号 + CAN ID + 固定长度CAN data
                                             │
                                             ▼
                                      transport.cpp
                            VSOCK 9999：发送任务01/02
                            VSOCK 10000：接收任务03
```

## 模块职责

- `analysis.cpp` 和 `rgb.cpp` 解码歌曲并生成 10ms 特征、电机曲线和 RGB 占空比。
- `export.cpp` 把离线分析写入 `results/<歌曲名>/`。只有 `--analyze` 会导出 CSV/SVG。
- `player.cpp` 按歌曲时间发送曲线；终端命令和任务 `03` 控制命令共用状态机。
- `protocol.cpp` 编码 1 字节任务号、4 字节小端扩展 CAN ID 和固定长度 CAN data。
- `transport.cpp` 固定连接 CID `2`：端口 `9999` 只发送任务 `01/02`，端口 `10000` 只接收任务 `03`。
- `ENABLE_UI` 控制终端交互编译；`ENABLE_SOCKET_IO` 控制 VSOCK 编译，默认都开启。
- `tools/plot_curves.py` 在 Orin 上把 ADB 拉回的 CSV 画成 PNG。

三条记录分别对应 CAN ID `0x700`、`0x703`、`0x701`，全都是 CAN FD 扩展帧且 BRS 开启；Socket 记录总长依次为 15、13、6 字节，记录本身不含独立 BRS 字段。Socket 只传应用数据，不表示物理 CAN 已发送。R 核转发以及物理 CAN FD/BRS 收发由对端程序实现。

原 Python 源码不可取得；乐句和情感算法按用户总结重实现，当前没有逐点对照 Python 输出。当前检查过的 G9H 和 Orin 内核都不支持创建 `AF_VSOCK`，所以源码和交叉构建可通过，但真实 VSOCK 收发仍未验收。

完整字节定义见[Socket 协议](SOCKET_QUICKSTART.md)。可选电脑播放见[电脑音频](NETWORK_AUDIO.md)。
