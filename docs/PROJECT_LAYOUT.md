# 项目目录、文件和程序框架

本文按当前 Git 跟踪的文件逐项说明。`build/`、`build-g9h/`、`.cache/`和`results/`属于本机构建、工具缓存或运行输出，里面的内容会随每次构建和分析变化，不是固定源码；这些目录在后文单独说明。歌曲文件也不进仓库，`music/`中只跟踪空目录标记。

## 先看程序怎么工作

### 离线分析：`./musicsync --analyze`

```text
music/中的WAV、MP3、FLAC
        │
        ▼
src/main.cpp 扫描曲库
        │
        ▼
src/analysis.cpp 解码为44.1kHz单声道PCM
        ├─ 10ms RMS、2048点STFT、32频带、onset和节拍
        ├─ 乐句/情感包络近似和电机速度、位置曲线
        └─ src/rgb.cpp 预先计算四种灯光占空比
        │
        ▼
src/export.cpp 写CSV、SVG和analysis.txt到results/<歌曲名>/
```

该入口不创建播放器、不连接VSOCK，也不播放声音。CSV保存完整的10ms数据；SVG为方便查看而抽样绘制。

### 交互运行：`./musicsync`

```text
src/main.cpp
  ├─ 扫描music/，按文件名排序
  ├─ 创建Player，连接对端CID 2的VSOCK端口9999和10000
  └─ 轮询终端输入和10000控制连接
         │ play / 收到0x701命令
         ▼
src/player.cpp 播放状态机和10ms时间线线程
  ├─ src/analysis.cpp 给当前歌曲产生电机/RGB曲线
  ├─ src/protocol.cpp 生成0x700电机和0x703灯光记录
  └─ src/transport.cpp 经9999发送任务01/02，经10000收任务03
```

任务03对应CAN ID `0x701`，其命令进入同一个Player状态机。程序只传VSOCK应用记录，不做A核到R核转发，也不直接发送物理CAN。三类记录约定为CAN FD扩展帧且BRS开启；记录字节和方向见[Socket交接说明](SOCKET_QUICKSTART.md)。当前G9H和Orin内核的VSOCK运行能力尚未通过，因此代码结构和交叉编译成功不等于链路已验收。

### 可选电脑音频：`./musicsync --audio`

该选项保留两条业务VSOCK，并额外让G9H应用监听TCP 19090。Orin/Ubuntu上的`musicsync-audio-player`连接到板端，接收44.1kHz单声道PCM并播放到电脑默认音频设备。默认交互不启用这个TCP监听，也不在G9H耳机孔播放。

## 根目录文件

| 文件 | 作用 |
|---|---|
| `.clang-format` | clang-format代码排版规则，主要约束大括号、缩进和单行宽度。 |
| `.gitignore` | 忽略构建目录、工具链缓存、曲线输出、歌曲文件和Python缓存；歌曲目录的`.gitkeep`仍会跟踪。 |
| `AGENTS.md` | 本项目长期协作约束：当前双VSOCK方向、CID/端口、CAN FD边界、板端改动登记和文档同步要求。 |
| `CMakeLists.txt` | 总构建入口；定义C++14目标、KissFFT/miniaudio静态库、核心库、应用和可选电脑播放器，以及静态链接/功能开关。 |
| `README.md` | 项目入口，说明用途、构建、运行命令和已知系统限制。 |
| `G9HMusicSync-handoff.zip` | 给同事的精简交接包；包含核心源码、交叉编译可执行文件和唯一的Socket交接文档，不含歌曲、测试目录或其他项目说明。 |

## 应用源码目录

### `include/musicsync/`：各模块共享的接口和数据格式

| 文件 | 作用 |
|---|---|
| `app.h` | 应用数据模型和模块接口。定义音频分析帧`Frame`、整曲数据`Analysis`、运行设置`Settings`、命令行选项`Options`、逻辑报文`Packet`以及`Player`/`Outputs`接口；固定对端CID也在这里。 |
| `wire.h` | 同事解析VSOCK记录时要用的协议常量：任务号`01/02/03`、CAN ID、每种payload和总记录长度、小端读写函数。这里的`0x80000000`是扩展帧标志，不是CAN FD或BRS标志。 |
| `rgb.h` | RGB算法对外接口：HSB转RGB占空比，以及为整首歌曲预先生成四种颜色模式。 |
| `network_audio.h` | 可选电脑音频客户端`RemoteAudio`的接口；加载PCM、发送播放/暂停等操作并查询电脑播放器进度。 |
| `audio_wire.h` | 电脑音频独立TCP协议的字节读写、完整收发和IPv4地址解析函数；与业务VSOCK/CAN记录无关。 |

### `src/`：程序实现

| 文件 | 作用 |
|---|---|
| `main.cpp` | 可执行程序入口。处理`--help`、`--version`、`--analyze`和交互入口；扫描`music/`，解析终端命令，轮询接收的控制命令。 |
| `analysis.cpp` | 解码WAV/MP3/FLAC并转成44.1kHz单声道浮点PCM；计算10ms音频特征、32频带、节拍和电机速度/位置轨迹。乐句与情感包络按现有总结近似实现。 |
| `rgb.cpp` | 按RGB规范把每帧低频、节拍和颜色模式转换成0–100占空比；为`spectrum`、`warm`、`cool`、`aurora`分别维护颜色状态。 |
| `player.cpp` | 播放控制状态机和定时工作线程。负责加载/切歌、开始/暂停/恢复/停止、强度/颜色修改，并把终端及`0x701`控制命令落实到同一组状态方法。 |
| `protocol.cpp` | 将曲线帧变成电机/灯光逻辑CAN消息，再编码为任务号+4字节小端CAN ID+固定长度payload；不直接操作CAN驱动。 |
| `transport.cpp` | 创建并连接两条AF_VSOCK/SOCK_STREAM连接；9999发送任务01/02，10000接收任务03；处理流式记录拼接并输出完整字节日志。 |
| `export.cpp` | 创建结果目录并导出`motor.csv`、`rgb.csv`、`features.csv`、`bands.csv`、`waveform.csv`、四类SVG和`analysis.txt`。图中是计划输出，不是硬件反馈。 |
| `network_audio.cpp` | 仅在`--audio`时打开TCP 19090并接收电脑播放器连接；把PCM和控制命令按音频协议发给电脑。 |
| `miniaudio_impl.c` | miniaudio的唯一实现编译单元；只启用文件解码，关闭板端声卡/ALSA设备后端，避免多个定义和无关音频设备依赖。 |

## 构建与工具目录

### `cmake/`

| 文件 | 作用 |
|---|---|
| `g9h.cmake` | CMake交叉编译配置，选择芯驰Linaro 7.3.1的AArch64 gcc/g++、归档工具和目标sysroot搜索规则。 |
| `features.h.in` | CMake模板；构建时生成头文件，把`ENABLE_UI`和`ENABLE_SOCKET_IO`变成0/1宏。 |

### `tools/`

| 文件 | 作用 |
|---|---|
| `build_g9h.sh` | 调用CMake和`cmake/g9h.cmake`，生成G9H AArch64程序；不操作板端。 |
| `deploy_adb.sh` | 把构建程序和本地`music/`曲库传到`/data/musicsync/`并设置程序权限；运行前应先核对板端变更清单。 |
| `collect_board.sh` | 通过板端shell只读采集内核、音频、设备节点、CAN、VSOCK和RPMsg信息。 |
| `plot_curves.py` | 在Orin/电脑上读ADB拉回的motor/rgb CSV，生成全曲和局部PNG/SVG及摘要JSON；G9H不运行此脚本。 |
| `audio_player.cpp` | Orin/Ubuntu可执行的电脑音频播放器；连接G9H TCP 19090，缓存PCM并使用电脑的miniaudio系统后端播放。它不处理CAN或VSOCK。 |

### `tests/`

| 文件 | 作用 |
|---|---|
| `vsock_cli.py` | 轻量命令入口检查：确认帮助/版本中的固定CID、端口和程序选项符合当前实现。它不连接VSOCK，也不验证CAN或R核。 |

## 文档目录

### `docs/`

| 文件 | 作用 |
|---|---|
| `BOARD_CHANGES.md` | 记录已发生的G9H文件覆盖、权限变化和实际验收；用于说明板端改了什么。 |
| `BOARD_STATUS.md` | G9H当前Linux镜像、音频、显示、SocketCAN、VSOCK和RPMsg能力及其对应用的影响。 |
| `CODE_GUIDE.md` | 看核心代码的建议顺序、各模块关键行为和容易混淆的通信边界。 |
| `COMMANDS.md` | 应用命令行、终端命令、交叉编译、ADB部署、分析结果取回和可选电脑音频命令。 |
| `COVERAGE.md` | Python总结中功能在C++的对应实现、不能逐点保证一致的算法和未验收部分。 |
| `DEPENDENCIES.md` | 编译器、静态第三方库、许可证、主机工具及运行时系统依赖。 |
| `IMPLEMENTATION.md` | 当前代码模块图、数据经过的处理阶段、编译开关和实现边界。 |
| `NETWORK_AUDIO.md` | `--audio`电脑播放的TCP方向、启动方式、音频缓冲和限制；它不是默认业务通信。 |
| `PROJECT_LAYOUT.md` | 本文件：目录、每个跟踪文件和运行框架的索引。 |
| `RGB_ALGORITHM.md` | C++灯光色相、饱和度、亮度、节拍pulse、EMA和四种模式的当前规则。 |
| `SOCKET_QUICKSTART.md` | 同事唯一需要的跨核交接文档：两条VSOCK连接、逐字节记录、CAN帧映射、构建/部署/联调步骤。 |
| `VERIFICATION.md` | 当前已运行的构建、命令检查、板端检查和仍未通过的VSOCK/跨核验收。 |

### `docs/specs/`

| 文件 | 作用 |
|---|---|
| `python-gateway.md` | 从用户总结整理的Python Gateway功能、参数、CAN ID和算法需求基线；不是当前C++实现代码。 |
| `rgb-duty.md` | 用户提供的RGB占空比算法精简规范；用于对照`rgb.cpp`和`RGB_ALGORITHM.md`。 |

## 第三方目录 `third_party/`

应用直接使用`miniaudio.h`做音频文件解码，使用KissFFT的两个C源文件做实数FFT。除下面注明的两个编译入口外，KissFFT目录中其余文件是上游项目的文档、封装、构建支持、许可证或独立示例工具，不会被本项目的CMake目标编译进MusicSync。

### `third_party/miniaudio.h`

| 文件 | 作用 |
|---|---|
| `miniaudio.h` | miniaudio单头文件库；`src/miniaudio_impl.c`启用实现。本项目配置为文件解码用途，不启用G9H声卡播放。 |

### `third_party/kissfft/`

| 文件 | 作用 |
|---|---|
| `.gitignore` | KissFFT上游仓库忽略规则。 |
| `.travis.yml` | KissFFT上游持续集成配置；不是MusicSync构建入口。 |
| `CHANGELOG` | KissFFT上游版本变更记录。 |
| `CMakeLists.txt` | KissFFT上游独立项目的CMake定义；MusicSync根目录有自己的构建定义。 |
| `COPYING` | KissFFT上游BSD许可证文本。 |
| `LICENSES/BSD-3-Clause` | KissFFT BSD-3-Clause许可证副本。 |
| `LICENSES/Unlicense` | 上游部分文件的Unlicense说明。 |
| `Makefile` | KissFFT上游独立构建/测试规则；本项目不调用它。 |
| `README.md` | KissFFT上游说明、构建方式及接口简介。 |
| `README.simd` | KissFFT上游SIMD构建和优化说明；当前MusicSync构建未启用其SIMD路径。 |
| `TIPS` | KissFFT上游使用和性能注意事项。 |
| `_kiss_fft_guts.h` | KissFFT内部实现头文件，被FFT源文件及上游工具使用。 |
| `cmake/JoinPaths.cmake` | 上游CMake路径拼接辅助函数；不参与MusicSync根CMake构建。 |
| `kfc.c` | KFC（Kiss FFT Cache）实现，为重复FFT配置提供缓存。当前应用没有编译它。 |
| `kfc.h` | KFC缓存接口声明。 |
| `kiss_fft.c` | 一维复数FFT核心实现；MusicSync静态库实际编译此文件。 |
| `kiss_fft.h` | 一维复数FFT类型和函数接口。 |
| `kiss_fft_log.h` | 上游日志级别和日志宏定义。 |
| `kiss_fftnd.c` | 多维复数FFT实现；当前应用没有编译它。 |
| `kiss_fftnd.h` | 多维复数FFT接口。 |
| `kiss_fftndr.c` | 多维实数FFT实现；当前应用没有编译它。 |
| `kiss_fftndr.h` | 多维实数FFT接口。 |
| `kiss_fftr.c` | 一维实数FFT实现；MusicSync静态库实际编译此文件。 |
| `kiss_fftr.h` | 一维实数FFT接口；`analysis.cpp`用它处理实数音频PCM。 |
| `kissfft-config.cmake.in` | 上游安装包生成CMake配置文件的模板。 |
| `kissfft.pc.in` | 上游生成pkg-config `.pc`文件的模板；MusicSync根CMake不使用它。 |
| `kissfft.hh` | KissFFT的C++模板封装。 |
| `kissfft_i32.hh` | KissFFT的32位整数C++封装/辅助实现。 |
| `tools/CMakeLists.txt` | KissFFT上游独立示例工具的构建规则；MusicSync不添加这些工具目标。 |
| `tools/Makefile` | KissFFT上游示例工具的Make构建规则；MusicSync不调用它。 |
| `tools/fftutil.c` | KissFFT命令行FFT/频谱处理示例程序。 |
| `tools/kiss_fastfir.c` | 使用FFT实现快速FIR滤波的上游示例程序。 |
| `tools/psdpng.c` | 上游功率谱PNG绘图示例，需要PNG库；不属于MusicSync目标，也不作为本项目依赖。 |

## 运行时目录和生成文件

这些目录可能在本机或板端存在，但不属于固定源码清单：

| 目录/文件模式 | 产生者和用途 |
|---|---|
| `music/` | 用户放入WAV、MP3、FLAC的曲库。仓库只跟踪`music/.gitkeep`，不提交歌曲。板端对应`/data/musicsync/music/`。 |
| `results/<歌曲名>/` | `--analyze`写出的分析结果：`motor.csv`（电机RPM/counts）、`rgb.csv`（RGB占空比）、`features.csv`（音频特征）、`bands.csv`（32频带）、`waveform.csv`（波形/RMS），`speed.svg`、`position.svg`、`rgb.svg`、`waveform.svg`和`analysis.txt`。 |
| `results/.../speed_rgb_full.*`、`speed_rgb_zoom.*`、`curve_summary.json` | `tools/plot_curves.py`读取CSV后生成的全曲图、局部图和范围摘要。 |
| `results/g9h-board/` | 用户从G9H ADB pull回来的结果归档位置；不是应用运行必须目录。 |
| `build/` | Orin本机构建目录，包含CMake生成文件、静态库和主机版`musicsync`/可选播放器。 |
| `build-g9h/` | AArch64交叉构建目录，包含G9H版可执行文件和CMake中间文件。 |
| `.cache/` | Orin上的Linaro工具链、QEMU和sysroot等本机构建资源；不推到板端。 |
| `.git/` | Git自己的对象、分支和提交数据库；不是应用代码。 |

## 从哪里开始读

先看`README.md`了解怎么运行；看`docs/COMMANDS.md`了解完整入口；跨核同事只需看`docs/SOCKET_QUICKSTART.md`。要追应用执行顺序，从`src/main.cpp`进入`src/player.cpp`，再看`src/analysis.cpp`、`src/rgb.cpp`、`src/protocol.cpp`和`src/transport.cpp`。看导出文件时读`src/export.cpp`，看电脑音频时读`src/network_audio.cpp`、`include/musicsync/audio_wire.h`和`tools/audio_player.cpp`。
