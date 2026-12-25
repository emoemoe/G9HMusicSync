# MusicSync Socket交接说明

MusicSync是客户端。同事的转发进程是服务端，先创建并监听两个本地Socket；MusicSync启动后连接它们。

```text
MusicSync                                      同事的转发进程
connect /tmp/musicsync-data.sock  ──────────▶  accept：接收电机和灯光数据
connect /tmp/musicsync-control.sock ◀──────────  accept：发送播放控制命令
```

数据连接只传任务`01`和`02`；控制连接只传任务`03`。两条连接都在G9H A核Linux内，只负责进程间通信。它们不会自动跨到R核，也不会自己发出物理CAN。R核转发和CAN FD扩展帧/BRS设置由同事的程序完成。

如果MusicSync提示某个Socket路径不存在，表示对端还没有启动或还没有监听该路径。先启动对端，再启动应用。`./musicsync --analyze`只生成CSV/SVG，不连接这两个Socket。

## 编译、ADB部署和运行

在Orin工程目录使用芯驰Linaro GCC 7.3.1交叉编译。`QEMU_LD_PREFIX`只让AArch64 Orin运行x86_64版旧交叉编译器，不会配置板端：

```sh
cd /home/byd/G9HMusicSync
export QEMU_LD_PREFIX="$PWD/.cache/x86-root"
export G9H_TOOLCHAIN_ROOT="$PWD/.cache/toolchains/gcc-linaro-7.3.1-2018.05-x86_64-aarch64-linux-gnu"
sh tools/build_g9h.sh
file build-g9h/musicsync
```

输出应为AArch64 ELF。先在本地`music/`放入有权使用的歌曲文件，再把程序和曲库放到板端可写目录。代码仓库和交接包不含歌曲文件：

```sh
adb -s 0123459876 push build-g9h/musicsync /data/musicsync/musicsync
adb -s 0123459876 push music /data/musicsync/
adb -s 0123459876 shell chmod 755 /data/musicsync/musicsync
adb -s 0123459876 shell /data/musicsync/musicsync --version
```

对端服务端也在G9H A核运行。先启动对端，再另开终端启动客户端：

```sh
adb -s 0123459876 shell /data/musicsync-peer
adb -s 0123459876 shell 'cd /data/musicsync && ./musicsync'
```

ADB只负责传文件和启动程序。两个进程连接后，业务Socket流量仍留在G9H A核Linux内。

## 记录字节格式

每条记录按以下顺序发送：

```text
任务号 1字节 | CAN ID 4字节小端 | CAN data 固定字节数
```

没有长度字段、序号、时间戳或额外CAN标志字段。接收方先读任务号，再按下表读完固定长度。`SOCK_STREAM`可能拆分或合并读写，不能假定一次`recv()`正好是一条记录。

| 连接和方向 | 任务号 | CAN ID字节 | CAN data长度 | 整条记录长度 |
|---|---:|---|---:|---:|
| data：MusicSync发送、对端接收 | `01` 电机 | `00 07 00 80`，扩展ID `0x80000700` | 10字节 | 15字节 |
| data：MusicSync发送、对端接收 | `02` 灯光 | `03 07 00 80`，扩展ID `0x80000703` | 8字节 | 13字节 |
| control：对端发送、MusicSync接收 | `03` 命令 | `01 07 00 80`，扩展ID `0x80000701` | 1字节 | 6字节 |

这不是Linux `canfd_frame`原始结构。对端取出4字节CAN ID和后面的CAN data，再由R核接口构造物理CAN帧。物理帧按扩展帧、CAN FD、BRS发送。Socket记录里没有BRS字节；BRS由R核发送代码设置。电机data为10字节；若R核CAN FD接口要求合法DLC，转发端补两个`00`使其成为12字节。

### 任务`01`：电机

| 记录偏移 | 内容 |
|---:|---|
| 0 | 任务号，固定`01` |
| 1–4 | CAN ID，固定`00 07 00 80` |
| 5 | 模式和状态：bit4是位置模式（0速度、1位置）；低4位状态（0停止、1启动/运行、2暂停、3恢复、4切歌过渡） |
| 6 | 方向：bit0水平、bit4垂直；0负向或零速，1正向 |
| 7–8 | 水平速度，int16小端，单位RPM |
| 9–10 | 垂直速度，int16小端，单位RPM |
| 11–12 | 水平位置，uint16小端，单位霍尔counts |
| 13–14 | 垂直位置，uint16小端，单位霍尔counts |

### 任务`02`：灯光

| 记录偏移 | 内容 |
|---:|---|
| 0 | 任务号，固定`02` |
| 1–4 | CAN ID，固定`03 07 00 80` |
| 5 | 灯光状态：0启动/恢复，1运行数据，2停止/暂停/切歌 |
| 6 | 红色占空比，范围0–100 |
| 7 | 绿色占空比，范围0–100 |
| 8 | 蓝色占空比，范围0–100 |
| 9 | 节拍标志，0或1 |
| 10–12 | 保留，固定为0 |

### 任务`03`：控制

| 记录偏移 | 内容 |
|---:|---|
| 0 | 任务号，固定`03` |
| 1–4 | CAN ID，固定`01 07 00 80` |
| 5 | 一字节命令码 |

| 命令码 | 应用动作 |
|---:|---|
| `00` | 停止 |
| `01` | 开始；暂停时恢复 |
| `02` | 上一首并开始 |
| `03` | 下一首并开始 |
| `04` | 暂停 |
| `05` | 恢复 |
| `06` | 强度增加0.1 |
| `07` | 强度减少0.1 |
| `08` | 切换到下一种颜色 |
| `09` | 切换到上一种颜色 |

例如，`03 01 07 00 80 01`表示控制任务、扩展ID `0x80000701`、命令`01`开始。

## 对端服务端示例

下面的最小示例在两个路径上监听：data连接打印收到的CAN ID和每个data字节；终端输入`0`到`9`后，control连接向MusicSync发送对应命令。保存为`peer.cpp`。它只演示G9H A核本地通信，不包含跨核或CAN发送代码。

```cpp
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static constexpr const char* kDataPath = "/tmp/musicsync-data.sock";
static constexpr const char* kControlPath = "/tmp/musicsync-control.sock";

static void die(const char* message) {
    perror(message);
    std::exit(1);
}

static int listen_local(const char* path) {
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) die("socket");
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::strncpy(address.sun_path, path, sizeof(address.sun_path) - 1);
    unlink(path);
    if (bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) die("bind");
    if (listen(fd, 1) < 0) die("listen");
    return fd;
}

static bool read_full(int fd, uint8_t* bytes, size_t size) {
    size_t used = 0;
    while (used < size) {
        const ssize_t count = recv(fd, bytes + used, size - used, 0);
        if (count == 0) return false;
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) die("recv");
        used += static_cast<size_t>(count);
    }
    return true;
}

static void write_full(int fd, const uint8_t* bytes, size_t size) {
    size_t sent = 0;
    while (sent < size) {
        const ssize_t count = send(fd, bytes + sent, size - sent, MSG_NOSIGNAL);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) die("send");
        sent += static_cast<size_t>(count);
    }
}

static void receive_data(int fd) {
    for (;;) {
        uint8_t task = 0;
        if (!read_full(fd, &task, 1)) return;
        const size_t data_size = task == 0x01 ? 10 : task == 0x02 ? 8 : 0;
        if (data_size == 0) {
            std::fprintf(stderr, "data连接收到未知任务%02X\n", task);
            return;
        }
        uint8_t body[14]{}; // CAN ID 4字节 + 最长CAN data 10字节。
        if (!read_full(fd, body, 4 + data_size)) return;
        const uint32_t id = uint32_t(body[0]) | (uint32_t(body[1]) << 8) |
                            (uint32_t(body[2]) << 16) | (uint32_t(body[3]) << 24);
        std::printf("任务%02X CAN_ID=0x%08X data=", task, id);
        for (size_t i = 0; i < data_size; ++i) std::printf(" %02X", body[4 + i]);
        std::printf("\n");
    }
}

static void send_command(int fd, uint8_t code) {
    const uint8_t record[6] = {0x03, 0x01, 0x07, 0x00, 0x80, code};
    write_full(fd, record, sizeof(record));
}

int main() {
    const int data_server = listen_local(kDataPath);
    const int control_server = listen_local(kControlPath);
    std::printf("已监听data和control两个Socket，等待MusicSync连接\n");
    const int data_fd = accept(data_server, nullptr, nullptr);
    if (data_fd < 0) die("accept data");
    const int control_fd = accept(control_server, nullptr, nullptr);
    if (control_fd < 0) die("accept control");

    std::thread reader(receive_data, data_fd);
    std::cout << "输入0到9向MusicSync发送控制命令。退出前先在MusicSync终端输入quit。\n";
    unsigned code = 0;
    while (std::cin >> code) {
        if (code > 9) {
            std::cout << "命令范围是0到9\n";
            continue;
        }
        send_command(control_fd, static_cast<uint8_t>(code));
    }

    reader.join();
    close(control_fd);
    close(data_fd);
    close(data_server);
    close(control_server);
    unlink(kDataPath);
    unlink(kControlPath);
    return 0;
}
```

在Orin工程目录编译对端参考程序：

```sh
"$G9H_TOOLCHAIN_ROOT/bin/aarch64-linux-gnu-g++" -std=c++14 -O2 -static -pthread peer.cpp -o musicsync-peer
adb -s 0123459876 push musicsync-peer /data/musicsync-peer
adb -s 0123459876 shell chmod 755 /data/musicsync-peer
```

在G9H上先启动`/data/musicsync-peer`，再启动`/data/musicsync/musicsync`。服务端必须先监听，因为MusicSync是客户端。真实转发程序收到任务`01/02`后才能交给R核；AF_UNIX本身不会跨核。

## 本机联调

Orin本机构建后运行以下测试。它启动MusicSync和两个Unix Socket服务端，向control连接分段发送一条开始命令，并检查data连接收到的电机、灯光CAN记录：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
python3 tests/two_socket_ipc.py build/musicsync
```
