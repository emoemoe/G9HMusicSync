# 依赖与静态构建

G9H程序静态编入音频解码和FFT所需的两个第三方组件。终端交互使用标准库；业务通信使用 Linux `AF_VSOCK`系统调用，不需要Socket第三方库。VSOCK是否可用取决于内核和平台传输支持；用户态静态链接不能补上缺失的内核支持。

| 组件 | 版本/来源 | 用途 | 许可证 |
|---|---|---|---|
| miniaudio | 0.11.23，`third_party/miniaudio.h` | WAV/MP3/FLAC解码和44.1kHz单声道转换；禁用设备IO | Public Domain或MIT |
| KissFFT | 仓库内`third_party/kissfft/` | 2048点FFT和32频带分析 | BSD-3-Clause |
| pthread | Linux/GCC运行库 | 分析/播放器线程 | 系统组件 |
| libm | Linux数学库 | FFT与曲线计算 | 系统组件 |
| AF_VSOCK | Linux内核UAPI与运行时 | 两条`SOCK_STREAM`连接：9999发送数据、10000接收控制 | 系统组件，无第三方库 |

板端不启用声卡，不需要ALSA、Qt、LVGL或curses。`--audio`时电脑播放器在Orin或Ubuntu上构建并使用电脑自己的声音后端；G9H端仍不依赖板载音频设备。

## 编译器

- Orin本机构建：系统C/C++编译器、CMake 3.16或更新版本、Python 3（仅运行绘图和测试脚本）。
- G9H交叉构建：芯驰Linaro GCC 7.3.1 AArch64工具链，路径由`G9H_TOOLCHAIN_ROOT`提供。
- 当前C++源代码依赖C++14；第三方库直接从仓库源码静态编译。

## VSOCK运行条件

程序包含Linux的`linux/vm_sockets.h`并调用`socket(AF_VSOCK, SOCK_STREAM, 0)`。构建时需要工具链sysroot提供该头文件；运行时内核及平台传输必须支持VSOCK。目标CID固定为`2`，统一定义在`include/musicsync/app.h`；数据端口`9999`，控制端口`10000`。当前已检查的G9H镜像和Orin内核返回`EAFNOSUPPORT`，说明这两个运行环境目前不能使用该地址族。

电脑播放器使用系统音频输出并通过ADB转发 TCP 19090；此功能独立于两条VSOCK。Orin需有可用声音输出和ADB；Ubuntu虚拟机需有可用虚拟声卡。

芯驰Linaro 7.3.1全静态链接时还要强制保留`pthread_join`；CMake已传入`--undefined=pthread_join`，避免停止或切歌时线程等待调用失效。

命令入口检查依赖Python标准库；因当前内核不支持VSOCK，仓库不提供可运行的本机VSOCK端到端测试。
