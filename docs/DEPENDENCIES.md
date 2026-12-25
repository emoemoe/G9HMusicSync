# 依赖与静态构建

G9H程序静态编入音频解码和FFT所需的两个第三方组件。终端交互使用标准库；Socket使用Linux `AF_UNIX`系统调用，不需要Socket第三方库。板端不启用声卡，不需要ALSA、Qt、LVGL或curses。

| 组件 | 版本/来源 | 用途 | 许可证 |
|---|---|---|---|
| miniaudio | 0.11.23，`third_party/miniaudio.h` | WAV/MP3/FLAC解码和44.1kHz单声道转换；禁用设备IO | Public Domain或MIT-0，见头文件 |
| KissFFT | 131.1.0，`third_party/kissfft/` | 音频频谱和32频带分析 | BSD-3-Clause，见上游COPYING |
| Linaro交叉工具链 | 7.3.1-2018.05 AArch64 GCC | 编译G9H ELF | 许可证随工具链 |

miniaudio和KissFFT静态链接进应用，G9H无需安装对应动态库。`tools/build_g9h.sh`使用全静态链接选项；定制构建可用`readelf -d build-g9h/musicsync`检查动态依赖。

Socket由Linux内核提供。两条`AF_UNIX/SOCK_STREAM`连接不需要额外库：应用连接数据路径发送电机/灯光记录，连接控制路径接收命令。AF_UNIX不跨Linux内核，也不发送物理CAN。

## Orin开发机工具

`tools/build_g9h.sh`从环境变量读取芯驰Linaro工具链和QEMU运行根目录。当前工具链是x86_64程序，在AArch64 Orin上由已安装的qemu-user-static/binfmt运行；QEMU不进入G9H程序。

`tools/plot_curves.py`需要Orin上的Python 3和matplotlib，负责把ADB拉回的CSV生成PNG/SVG，不在G9H运行。`tests/two_socket_ipc.py`只使用Python标准库，启动本机MusicSync并检查两条Unix Socket的收发方向。

终端交互无额外UI库。G9H当前无可用显示设备节点；以后如需图形界面，必须先取得BSP显示设备信息。

## 可选电脑播放器

`musicsync-audio-player`复用仓库的miniaudio头文件，不需下载新第三方库。电脑播放器动态使用系统已有PulseAudio/ALSA音频库，不是全静态程序；G9H主程序继续全静态。CMake只在非交叉、非全静态构建时生成电脑播放器。

Orin需有可用系统声音输出和ADB；Ubuntu虚拟机需有可用虚拟声卡。USB ADB转发不要求G9H联网。

芯驰Linaro 7.3.1全静态链接时还要强制保留`pthread_join`；CMake已传入`--undefined=pthread_join`，避免停止或切歌时线程等待调用失效。
