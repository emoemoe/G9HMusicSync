/*
 * 运行控制状态机：终端命令和0x701命令共用本文件中的Player接口。
 * 主线程负责状态修改，工作线程按真实歌曲时间发送电机和灯光曲线。
 */
#include "musicsync/app.h"
#include "musicsync/network_audio.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <iostream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace ms {
struct Player::Impl {
    Options options;
    Analysis analysis;
    size_t track = 0;
    mutable std::mutex mutex;
    std::condition_variable cv;
    std::thread worker;
    bool cancel = false, paused = false, pause_ack = false;
    uint8_t stop_kind = 3;
    std::unique_ptr<Outputs> outputs;
    std::unique_ptr<RemoteAudio> audio;
    std::string state = "Idle", failure;
    size_t frame_index = 0;

    explicit Impl(Options value) : options(std::move(value)) {}

    // 工作线程按10毫秒曲线时钟发送数据；暂停期间冻结进度并保持socket连接。
    void run() {
        try {
            Settings settings;
            {
                std::lock_guard<std::mutex> lock(mutex);
                settings = options.settings;
            }
            if (audio) audio->command(2);
            outputs->send(Frame{}, settings, 1);
            auto origin = std::chrono::steady_clock::now();
            size_t next = 0;

            while (next < analysis.frames.size()) {
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    if (cancel) break;
                    if (paused) {
                        const auto pause_start = std::chrono::steady_clock::now();
                        settings = options.settings;
                        lock.unlock();
                        if (audio) audio->command(3);
                        outputs->send(analysis.frames[std::min(next, analysis.frames.size() - 1)], settings, 4);
                        lock.lock();
                        pause_ack = true;
                        cv.notify_all();
                        cv.wait(lock, [&] { return cancel || !paused; });
                        if (cancel) break;
                        settings = options.settings;
                        lock.unlock();
                        origin += std::chrono::steady_clock::now() - pause_start;
                        if (audio) audio->command(4);
                        outputs->send(analysis.frames[next], settings, 5);
                        lock.lock();
                        pause_ack = false;
                        cv.notify_all();
                    }
                    settings = options.settings;
                }

                // 可选音频使用电脑回调提交位置；声卡实际可听时刻还包含设备缓冲延迟。
                const double seconds = audio ? double(audio->command(6)) / sample_rate :
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - origin).count();
                if (seconds + 1e-8 >= analysis.frames[next].time) {
                    // 调度落后时跳过过期帧，避免补发已经过时的电机目标。
                    const size_t due = std::min(analysis.frames.size() - 1, size_t(seconds / .01));
                    next = std::max(next, due);
                    outputs->send(analysis.frames[next], settings, 2);
                    ++next;
                    std::lock_guard<std::mutex> lock(mutex);
                    frame_index = next;
                } else {
                    std::unique_lock<std::mutex> lock(mutex);
                    cv.wait_for(lock, std::chrono::milliseconds(audio ? 5 : 1), [&] { return cancel || paused; });
                }
            }

            Settings final_settings;
            uint8_t final_kind;
            {
                std::lock_guard<std::mutex> lock(mutex);
                final_settings = options.settings;
                final_kind = stop_kind;
            }
            if (audio) audio->command(5);
            outputs->send(analysis.frames[std::min(frame_index, analysis.frames.size() - 1)],
                          final_settings, final_kind);
            {
                std::lock_guard<std::mutex> lock(mutex);
                state = cancel ? "Ready" : "Finished";
            }
        } catch (const std::exception& error) {
            if (audio) { try { audio->command(5); } catch (...) {} }
            Settings current;
            {
                std::lock_guard<std::mutex> lock(mutex);
                current = options.settings;
            }
            if (outputs) {
                try { outputs->send(Frame{}, current, 3); } catch (...) {}
            }
            std::lock_guard<std::mutex> lock(mutex);
            failure = error.what();
            state = "Error";
        }
        cv.notify_all();
    }
};

Player::Player(Options options) : impl_(new Impl(std::move(options))) {}
Player::~Player() { stop(); }

void Player::stop(uint8_t kind) {
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->cancel = true;
        impl_->paused = false;
        impl_->stop_kind = kind;
    }
    impl_->cv.notify_all();
    if (impl_->worker.joinable()) impl_->worker.join();
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->state != "Error") impl_->state = impl_->analysis.frames.empty() ? "Idle" : "Ready";
}

// 切歌前先停掉旧线程，再替换已经解码好的控制曲线。
void Player::load(size_t index) {
    stop();
    if (index >= impl_->options.inputs.size()) throw std::runtime_error("曲库为空");
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->state = "Loading";
        impl_->failure.clear();
    }
    try {
        Analysis track = analyze(impl_->options.inputs[index], 600);
        if (impl_->audio) impl_->audio->load(track.pcm);
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->analysis = std::move(track);
        impl_->track = index;
        impl_->frame_index = 0;
        impl_->state = "Ready";
    } catch (...) {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->state = "Error";
        throw;
    }
}

void Player::start() {
    if (active()) throw std::runtime_error("歌曲已经在运行或暂停");
    stop();
    connect_outputs();
    impl_->outputs->begin_session();
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->analysis.frames.empty() || impl_->state == "Error")
        throw std::runtime_error("没有可播放的曲目");
    impl_->cancel = false;
    impl_->paused = false;
    impl_->pause_ack = false;
    impl_->stop_kind = 3;
    impl_->frame_index = 0;
    impl_->failure.clear();
    impl_->state = "Playing";
    impl_->worker = std::thread([this] { impl_->run(); });
}

// 等待工作线程确认暂停帧已发送，避免暂停和恢复命令被合并。
void Player::pause() {
    std::unique_lock<std::mutex> lock(impl_->mutex);
    if (impl_->state != "Playing") throw std::runtime_error("当前歌曲未运行");
    impl_->paused = true;
    impl_->state = "Paused";
    impl_->cv.notify_all();
    if (!impl_->cv.wait_for(lock, std::chrono::seconds(5), [&] {
            return impl_->pause_ack || impl_->state != "Paused";
        })) throw std::runtime_error("等待暂停帧超时");
}

void Player::resume() {
    std::unique_lock<std::mutex> lock(impl_->mutex);
    if (impl_->state != "Paused") throw std::runtime_error("当前歌曲未暂停");
    impl_->paused = false;
    impl_->state = "Playing";
    impl_->cv.notify_all();
    if (!impl_->cv.wait_for(lock, std::chrono::seconds(5), [&] {
            return !impl_->pause_ack || impl_->state != "Playing";
        })) throw std::runtime_error("等待恢复帧超时");
}

void Player::next(int delta) {
    const size_t count = impl_->options.inputs.size();
    if (count == 0) throw std::runtime_error("曲库为空");
    stop(6);
    const size_t target = delta > 0 ? (impl_->track + 1) % count : (impl_->track + count - 1) % count;
    load(target);
    start();
}

void Player::set_amplitude(double value) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->options.settings.amplitude = std::max(0.0, std::min(3.0, value));
}

void Player::change_amplitude(double delta) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->options.settings.amplitude = std::max(0.0, std::min(3.0,
        impl_->options.settings.amplitude + delta));
}

void Player::set_color(const std::string& value) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->options.settings.color = value;
}

void Player::change_color(int direction) {
    static const std::array<const char*, 4> colors = {{"spectrum", "warm", "cool", "aurora"}};
    std::lock_guard<std::mutex> lock(impl_->mutex);
    size_t index = 0;
    for (size_t i = 0; i < colors.size(); ++i)
        if (impl_->options.settings.color == colors[i]) index = i;
    index = direction >= 0 ? (index + 1) % colors.size() : (index + colors.size() - 1) % colors.size();
    impl_->options.settings.color = colors[index];
}

std::string Player::status() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    std::ostringstream text;
    std::string path = impl_->analysis.path;
    const size_t slash = path.find_last_of("/\\");
    if (slash != std::string::npos) path.erase(0, slash + 1);
    text << impl_->state << " track=" << (path.empty() ? "-" : path)
         << " time=" << std::min(impl_->analysis.duration, impl_->frame_index * .01)
         << "/" << impl_->analysis.duration << " bpm=" << impl_->analysis.bpm
         << " intensity=" << impl_->options.settings.amplitude
         << " color=" << impl_->options.settings.color;
    if (!impl_->analysis.frames.empty()) {
        const auto& frame = impl_->analysis.frames[
            std::min(impl_->frame_index, impl_->analysis.frames.size() - 1)];
        const auto color = rgb(frame, impl_->options.settings.color);
        text << " rpm=" << frame.h_speed << ',' << vertical_speed(frame, impl_->options.settings)
             << " rgb=" << unsigned(color[0]) << ',' << unsigned(color[1]) << ',' << unsigned(color[2]);
    }
    text << " audio=" << (impl_->audio ? impl_->options.audio_endpoint : "off");
    if (!impl_->failure.empty()) text << " error=" << impl_->failure;
    return text.str();
}

bool Player::active() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->state == "Playing" || impl_->state == "Paused";
}

void Player::wait() {
    if (impl_->worker.joinable()) impl_->worker.join();
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->failure.empty()) throw std::runtime_error(impl_->failure);
}

void Player::connect_outputs() {
    if (!impl_->outputs) impl_->outputs.reset(new Outputs());
    if (!impl_->options.audio_endpoint.empty() && !impl_->audio)
        impl_->audio.reset(new RemoteAudio(impl_->options.audio_endpoint));
}

size_t Player::track_index() const { return impl_->track; }

// 0x701单字节命令：0停、1开、2上首、3下首、4暂停、5恢复、6/7调强度、8/9切颜色。
void Player::process_commands() {
    if (!impl_->outputs) return;
    for (const uint8_t command : impl_->outputs->commands()) {
        if (command == 0) stop();
        else if (command == 1) {
            if (status().find("Paused") == 0) resume();
            else if (!active()) start();
        } else if (command == 2) next(-1);
        else if (command == 3) next(1);
        else if (command == 4 && status().find("Playing") == 0) pause();
        else if (command == 5 && status().find("Paused") == 0) resume();
        else if (command == 6) change_amplitude(.1);
        else if (command == 7) change_amplitude(-.1);
        else if (command == 8) change_color(1);
        else if (command == 9) change_color(-1);
        std::cout << "[0x701] code=" << unsigned(command) << ' ' << status() << '\n' << std::flush;
    }
}
}
