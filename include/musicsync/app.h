/*
 * 应用内部接口和数据模型。使用C++14，禁止依赖Python运行时。
 * R核无需包含此文件；跨核解析只需独立的wire.h及业务协议文档。
 */
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ms {
constexpr uint32_t kVsockPeerCid = 2; // 对端固定CID；如域映射变化，只改这里。
constexpr unsigned sample_rate = 44100;
constexpr unsigned hop = 441;
struct Frame {
    // time为歌曲内秒数；raw_rms为PCM幅值，rms为增强归一化包络，centroid单位Hz。
    double time = 0;
    float rms = 0, raw_rms=0, loudness=0, beat_energy=0, onset = 0, centroid = 0;
    float h_speed = 0, v_speed = 0, h_position = 2000, v_position = 1500; // RPM / 霍尔counts。
    std::array<float,32> bands{};
    std::array<std::array<uint8_t,3>,4> colors{}; // spectrum/warm/cool/aurora，每色RGB占空比0..100。
    bool beat = false;
};
struct Analysis {
    // 一次加载拥有整曲PCM和控制帧；运行控制时间线期间不可更换，切歌须先停止worker。
    std::string path;
    std::vector<float> pcm;
    std::vector<Frame> frames;
    double duration = 0, bpm = 0;
    std::string character;
};
struct Settings {
    // intensity只影响垂直电机目标，颜色模式只影响灯光占空比。
    double amplitude = .9;
    std::string color = "spectrum";
    bool position_mode = false;
};
struct Options {
    std::vector<std::string> inputs;
    Settings settings;
    std::string audio_endpoint; // 空字符串表示关闭可选电脑音频。
};
Analysis analyze(const std::string& path, double max_seconds);
std::array<uint8_t,3> rgb(const Frame& f, const std::string& mode);
float vertical_speed(const Frame& f,const Settings& s);
float vertical_position(const Frame& f,const Settings& s);
void ensure_directory(const std::string& path);
void export_curves(const Analysis& a, const Settings& settings, const std::string& dir);
struct Packet {
    // 逻辑CAN消息，不是可直接write的Linux canfd_frame，也不是裸发送的C++结构体。
    uint8_t channel = 0, kind = 2, flags = 0, length = 0;
    uint16_t id = 0;
    uint32_t sequence = 0, session = 0;
    uint64_t time_us = 0;
    std::array<uint8_t,64> data{};
};
Packet motor_packet(const Frame& f, const Settings& settings, uint8_t kind);
Packet light_packet(const Frame& f, const std::string& color, uint8_t kind);
std::vector<uint8_t> wire_encode(const Packet& p);
class Outputs {
public:
    // 构造时连接两个VSOCK端口；析构时关闭；begin_session不重连。
    Outputs();
    ~Outputs();
    Outputs(const Outputs&) = delete;
    Outputs& operator=(const Outputs&) = delete;
    void send(const Frame& f, const Settings& settings, uint8_t kind);
    void begin_session();
    std::vector<uint8_t> commands();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
class Player {
public:
    // 控制方法由主线程调用；实现内部协调控制线程和共享状态。
    explicit Player(Options options);
    ~Player();
    void load(size_t index);
    void start();
    void pause();
    void resume();
    void stop(uint8_t kind=3);
    void next(int delta);
    void set_amplitude(double value);
    void change_amplitude(double delta);
    void set_color(const std::string& value);
    void change_color(int direction);
    std::string status() const;
    bool active() const;
    void wait();
    void connect_outputs();
    void process_commands();
    size_t track_index() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
bool valid_color(const std::string& color);
}
