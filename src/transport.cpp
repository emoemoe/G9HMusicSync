/*
 * 两条VSOCK连接各管一件事：数据端口发送电机、灯光记录，控制端口接收命令。
 * 应用是客户端；对端服务分别监听端口9999和10000。
 */
#include "musicsync/app.h"
#include "musicsync/features.h"
#include "musicsync/wire.h"
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <sys/socket.h>
#include <linux/vm_sockets.h>
#include <unistd.h>

namespace ms {
struct Outputs::Impl {
    uint32_t session = 0;
    uint32_t sequence[2] = {0, 0};
    int data_fd = -1;
    int control_fd = -1;
    std::mutex mutex;
    std::array<uint8_t, MS_COMMAND_RECORD_SIZE> command_record{};
    size_t command_used = 0;
    uint64_t last_trace[2] = {0, 0};
    bool trace_seen[2] = {false, false};

    // 日志打印完整记录字节，便于两端直接对照。
    void trace(const Packet& packet, const char* direction) {
        if (packet.kind == 2) {
            const size_t channel = packet.channel - 1;
            if (trace_seen[channel] && packet.time_us >= last_trace[channel] &&
                packet.time_us - last_trace[channel] < 100000) return;
            trace_seen[channel] = true;
            last_trace[channel] = packet.time_us;
        }

        const auto bytes = wire_encode(packet);
        std::ostringstream line;
        line << "[SOCKET " << direction << "] task=0x"
             << std::hex << std::uppercase << unsigned(bytes[0])
             << " can_id=0x" << (MS_CAN_EFF_FLAG | uint32_t(packet.id)) << std::dec
             << " bytes=" << bytes.size() << " data=";
        for (size_t i = 0; i < bytes.size(); ++i) {
            if (i) line << ' ';
            line << std::hex << std::setw(2) << std::setfill('0') << unsigned(bytes[i]);
        }
        std::fprintf(stderr, "%s\n", line.str().c_str());
    }

    ~Impl() {
        if (data_fd >= 0) ::close(data_fd);
        if (control_fd >= 0) ::close(control_fd);
    }
};

namespace {
#if ENABLE_SOCKET_IO
constexpr uint32_t kDataPort = 9999;
constexpr uint32_t kControlPort = 10000;

// 连接固定对端CID上的一个VSOCK端口；CID统一在app.h中设置。
int connect_vsock(uint32_t port) {
    int socket_fd = ::socket(AF_VSOCK, SOCK_STREAM, 0);
    if (socket_fd < 0) {
        std::ostringstream message;
        message << "创建VSOCK失败 cid=" << kVsockPeerCid << " port=" << port
                << ": " << std::strerror(errno);
        throw std::runtime_error(message.str());
    }

    sockaddr_vm address{};
    address.svm_family = AF_VSOCK;
    address.svm_cid = kVsockPeerCid;
    address.svm_port = port;
    if (::connect(socket_fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        const std::string reason = std::strerror(errno);
        ::close(socket_fd);
        std::ostringstream message;
        message << "连接VSOCK失败 cid=" << kVsockPeerCid << " port=" << port << ": " << reason;
        throw std::runtime_error(message.str());
    }
    return socket_fd;
}

// SOCK_STREAM可能分多次写完一条记录；这里写到整条记录结束。
void send_record(int socket_fd, const uint8_t* bytes, size_t size) {
    size_t sent = 0;
    while (sent < size) {
        const ssize_t count = ::send(socket_fd, bytes + sent, size - sent, MSG_NOSIGNAL);
        if (count > 0) sent += static_cast<size_t>(count);
        else if (count < 0 && errno == EINTR) continue;
        else throw std::runtime_error(std::string("socket发送失败: ") + std::strerror(errno));
    }
}

// 控制连接设为非阻塞，让终端循环还能继续响应输入。
void set_nonblocking(int socket_fd) {
    const int flags = ::fcntl(socket_fd, F_GETFL, 0);
    if (flags < 0 || ::fcntl(socket_fd, F_SETFL, flags | O_NONBLOCK) < 0)
        throw std::runtime_error(std::string("设置Socket为非阻塞失败: ") + std::strerror(errno));
}
#endif
}

Outputs::Outputs() : impl_(new Impl) {
    static std::atomic<uint32_t> next_session{1};
    impl_->session = next_session.fetch_add(1);
#if ENABLE_SOCKET_IO
    impl_->data_fd = connect_vsock(kDataPort);
    impl_->control_fd = connect_vsock(kControlPort);
    set_nonblocking(impl_->control_fd);
#else
    throw std::runtime_error("Socket通信在编译时已关闭");
#endif
}

Outputs::~Outputs() = default;

void Outputs::send(const Frame& frame, const Settings& settings, uint8_t kind) {
#if ENABLE_SOCKET_IO
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Packet packets[] = {
        motor_packet(frame, settings, kind),
        light_packet(frame, settings.color, kind)
    };
    for (size_t i = 0; i < 2; ++i) {
        Packet& packet = packets[i];
        packet.sequence = impl_->sequence[i]++;
        packet.session = impl_->session;
        const auto bytes = wire_encode(packet);
        send_record(impl_->data_fd, bytes.data(), bytes.size());
        impl_->trace(packet, "data TX");
    }
#else
    (void)frame;
    (void)settings;
    (void)kind;
#endif
}

void Outputs::begin_session() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    ++impl_->session;
    impl_->sequence[0] = impl_->sequence[1] = 0;
    impl_->trace_seen[0] = impl_->trace_seen[1] = false;
}

std::vector<uint8_t> Outputs::commands() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    std::vector<uint8_t> result;
#if ENABLE_SOCKET_IO
    uint8_t input[64];
    for (;;) {
        const ssize_t count = ::recv(impl_->control_fd, input, sizeof(input), 0);
        if (count < 0 && errno == EINTR) continue;
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (count <= 0) throw std::runtime_error("控制Socket已断开");

        for (ssize_t i = 0; i < count; ++i) {
            const uint8_t byte = input[i];
            if (impl_->command_used == 0) {
                if (byte != MS_TASK_COMMAND)
                    throw std::runtime_error("收到的任务号不是控制任务03");
                impl_->command_record[impl_->command_used++] = byte;
                continue;
            }

            impl_->command_record[impl_->command_used++] = byte;
            if (impl_->command_used != MS_COMMAND_RECORD_SIZE) continue;

            const uint32_t id = ms_read_le32(impl_->command_record.data() + MS_TASK_ID_SIZE);
            const uint8_t code = impl_->command_record[MS_RECORD_HEADER_SIZE];
            if (id != MS_COMMAND_CAN_ID) throw std::runtime_error("控制记录的CAN ID不是0x701");
            if (code > 9) throw std::runtime_error("0x701命令码必须为0到9");

            Packet packet;
            packet.channel = 3;
            packet.kind = 7;
            packet.id = 0x701;
            packet.length = 1;
            packet.flags = 7;
            packet.data[0] = code;
            impl_->trace(packet, "control RX");
            result.push_back(code);
            impl_->command_used = 0;
        }
    }
#endif
    return result;
}
}
