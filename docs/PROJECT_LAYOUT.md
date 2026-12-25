# 项目目录与文件说明

当前工程使用C++14。运行需要`musicsync`、`music/`曲库和两个Socket对端；`results/`是分析输出。构建目录、缓存和分析结果不是源码。

## 根目录和目录

| 路径 | 用途 |
|---|---|
| `AGENTS.md` | 项目协作记忆：代码改动同步文档、协议当前规则和板端变更登记 |
| `CMakeLists.txt` | 主程序、可选电脑播放器、静态第三方库和编译开关 |
| `README.md` | 项目入口、构建、运行与边界 |
| `music/` | 运行时曲库目录；歌曲文件不进入代码仓库或交接包，部署前提供可解码歌曲 |
| `include/musicsync/` | 应用接口、记录字节定义和可选音频协议 |
| `src/` | 分析、曲线、播放器状态机、Socket通信、协议及导出实现 |
| `tests/` | 本机双Socket进程间集成测试 |
| `tools/` | G9H交叉编译、ADB部署、曲线绘图和电脑播放器 |
| `cmake/` | G9H AArch64工具链设置和功能开关模板 |
| `third_party/` | 静态编译所需的miniaudio与KissFFT源码 |
| `docs/` | 当前命令、Socket协议、算法、功能覆盖、依赖和板端说明 |
| `results/` | 应用CSV/SVG以及绘图脚本生成的图像 |
| `build/`、`build-g9h/` | 本机和G9H构建输出 |
| `.cache/` | 本机交叉工具链/QEMU资源；不上传板端 |

## 源码和公共接口

| 文件 | 内容 |
|---|---|
| `include/musicsync/app.h` | 分析帧、曲库、参数、数据包、Player和Outputs接口 |
| `include/musicsync/wire.h` | 任务号、CAN ID、记录长度和小端读写辅助函数 |
| `include/musicsync/rgb.h` | RGB算法状态和处理入口 |
| `include/musicsync/audio_wire.h` | 可选电脑音频的独立TCP数据格式 |
| `src/main.cpp` | `--analyze`、交互入口、曲库扫描和终端命令 |
| `src/analysis.cpp` | 音频解码、重采样、RMS/FFT/节拍和电机轨迹 |
| `src/rgb.cpp` | 四种RGB模式和占空比算法 |
| `src/player.cpp` | 曲线时钟、播放状态机和0x701命令执行 |
| `src/protocol.cpp` | 电机/灯光payload及任务号、CAN ID记录编码 |
| `src/transport.cpp` | data/control两个AF_UNIX连接及CAN记录日志 |
| `src/export.cpp` | 每首歌的CSV、SVG和分析摘要 |
| `src/network_audio.cpp` | 只在`--audio`时使用的电脑音频TCP连接 |
| `src/miniaudio_impl.c` | miniaudio唯一实现编译单元，关闭声卡设备后端 |
| `tools/audio_player.cpp` | Orin/Ubuntu电脑播放器，不部署到G9H |

## 构建、测试和文档

| 文件 | 内容 |
|---|---|
| `tools/build_g9h.sh` | 芯驰Linaro GCC 7.3.1 AArch64交叉编译 |
| `tools/deploy_adb.sh` | 上传程序和运行曲库到`/data/musicsync/` |
| `tools/plot_curves.py` | 将ADB拉回的曲线绘成PNG/SVG |
| `tools/collect_board.sh` | 只读检查ADB设备系统和节点 |
| `tests/two_socket_ipc.py` | 验证数据/控制Socket分离、任务字节和流式接收 |
| `cmake/g9h.cmake` | AArch64编译器和sysroot搜索规则 |
| `cmake/features.h.in` | 生成终端与Socket编译开关 |
| `third_party/miniaudio.h` | WAV/MP3/FLAC解码器 |
| `third_party/kissfft/` | KissFFT上游源码和许可证 |
| `docs/SOCKET_QUICKSTART.md` | 给同事的唯一Socket协议、编译部署和对端示例文档 |
| `docs/COMMANDS.md` | 运行模式、终端命令、构建、ADB和曲线回传 |
| `docs/IMPLEMENTATION.md` | 数据流、模块责任和运行方式 |
| `docs/CODE_GUIDE.md` | 阅读顺序、状态机和Socket约束 |
| `docs/COVERAGE.md` | Python总结功能覆盖与验证边界 |
| `docs/RGB_ALGORITHM.md` | 灯光占空比算法和模式表 |
| `docs/DEPENDENCIES.md` | 静态依赖、许可证和Orin工具 |
| `docs/BOARD_STATUS.md` | G9H当前系统音频、显示、CAN和通信状态 |
| `docs/BOARD_CHANGES.md` | 板端已知文件及本轮实际写入范围 |
| `docs/VERIFICATION.md` | 本机、交叉编译和板端当前验收结果 |
| `docs/NETWORK_AUDIO.md` | 可选电脑播放方式和边界 |
| `docs/specs/python-gateway.md` | 用户提供的Python Gateway行为总结 |
| `docs/specs/rgb-duty.md` | 用户提供的RGB占空比规范 |

建议先看`README.md`和`COMMANDS.md`，跨进程接入只看`SOCKET_QUICKSTART.md`。要追踪模块责任时再看本文件和`CODE_GUIDE.md`。
