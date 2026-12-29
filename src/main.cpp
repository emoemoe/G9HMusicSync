/*
 * 只有两个运行入口：--analyze只生成曲线；交互模式连接两个VSOCK端口。
 * 播放一词表示按歌曲时间发送电机/灯光曲线，不代表输出耳机音频。
 */
#include "musicsync/app.h"
#include "musicsync/features.h"
#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <dirent.h>
#include <iostream>
#include <poll.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {
volatile std::sig_atomic_t interrupted = 0;
void on_signal(int) { interrupted = 1; }

void help() {
    std::cout << "MusicSync 0.9.0 - G9H Linux\n"
              << "用法：\n"
              << "  ./musicsync --analyze  分析music/内全部歌曲，只生成CSV/SVG，不连接Socket\n"
              << "  ./musicsync            交互模式，连接两个VSOCK端口\n"
              << "  ./musicsync --audio    交互模式并额外启用电脑音频\n"
              << "  ./musicsync --help     显示帮助\n"
              << "  ./musicsync --version  显示版本和编译开关\n\n"
              << "终端命令：play、pause、resume、stop、prev、next、intensity 0..3、\n"
              << "          color spectrum|warm|cool|aurora、status、help、quit\n\n"
              << "曲库：当前目录下music/中的WAV、MP3、FLAC，按文件名排序。\n"
              << "结果：--analyze写入results/<歌曲名>/；可用adb pull拉回Orin。\n"
              << "固定对端CID=" << ms::kVsockPeerCid
              << "；数据端口=9999，只发电机和灯光记录；控制端口=10000，只收命令。\n"
              << "交互运行前，对端需先监听这两个端口；板端内核需支持AF_VSOCK。\n"
              << "默认不播放声音；--audio才通过TCP交给电脑播放，G9H不打开声卡。\n"
              << "0x701：0停止，1开始/暂停时恢复，2上一首，3下一首，4暂停，5恢复，\n"
              << "       6/7强度增加/减少0.1，8/9切换下一种/上一种颜色。\n";
}

void version() {
    std::cout << "MusicSync 0.9.0 UI=" << ENABLE_UI
              << " SOCKET_IO=" << ENABLE_SOCKET_IO
              << " TRANSPORT=VSOCK PEER_CID=" << ms::kVsockPeerCid
              << " DATA_PORT=9999 CONTROL_PORT=10000\n";
}

// 曲库只接收普通文件，并按小写扩展名过滤支持的音频格式。
std::vector<std::string> music_files() {
    DIR* directory = ::opendir("music");
    if (!directory) throw std::runtime_error("找不到music/曲库目录");
    std::vector<std::string> files;
    while (dirent* entry = ::readdir(directory)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        const std::string path = "music/" + name;
        struct stat info{};
        if (::stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) continue;
        const size_t dot = name.find_last_of('.');
        if (dot == std::string::npos) continue;
        std::string extension = name.substr(dot);
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        if (extension == ".wav" || extension == ".mp3" || extension == ".flac")
            files.push_back(path);
    }
    ::closedir(directory);
    std::sort(files.begin(), files.end());
    if (files.empty()) throw std::runtime_error("music/中没有WAV、MP3或FLAC歌曲");
    return files;
}

std::string result_directory(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    const size_t start = slash == std::string::npos ? 0 : slash + 1;
    const size_t dot = path.find_last_of('.');
    const size_t end = dot == std::string::npos || dot < start ? path.size() : dot;
    return "results/" + path.substr(start, end - start);
}

// --analyze遍历整张曲库；本函数不创建Player，也不会尝试连接任何socket。
int analyze_library() {
    const auto files = music_files();
    ms::Settings settings;
    for (const auto& path : files) {
        const auto analysis = ms::analyze(path, 600);
        const std::string output = result_directory(path);
        ms::export_curves(analysis, settings, output);
        std::cout << "已分析 " << path << " duration=" << analysis.duration
                  << " bpm=" << analysis.bpm << " frames=" << analysis.frames.size()
                  << " output=" << output << '\n';
    }
    return 0;
}

// 拒绝空字符串、尾随字符、非有限值和超出允许范围的强度。
#if ENABLE_UI && ENABLE_SOCKET_IO
double intensity_value(const std::string& text) {
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(text.c_str(), &end);
    if (text.empty() || end != text.c_str() + text.size() || errno ||
        !std::isfinite(value) || value < 0 || value > 3)
        throw std::runtime_error("强度范围是0到3");
    return value;
}

void print_help() { help(); }

// 交互命令和收到的0x701都通过Player的同一组状态方法执行。
bool run_command(ms::Player& player, const std::string& line) {
    std::istringstream input(line);
    std::string command, argument, extra;
    input >> command;
    if (command.empty()) return true;
    input >> argument;
    if (input >> extra) throw std::runtime_error("每次只输入一条命令及一个参数");

    if (command == "quit") {
        if (!argument.empty()) throw std::runtime_error("quit不需要参数");
        player.stop();
        return false;
    }
    if (command == "help") {
        if (!argument.empty()) throw std::runtime_error("help不需要参数");
        print_help();
        return true;
    }
    if (command == "status") {
        if (!argument.empty()) throw std::runtime_error("status不需要参数");
    } else if (command == "play") {
        if (!argument.empty()) throw std::runtime_error("play不需要参数");
        if (player.status().find("Paused") == 0) player.resume();
        else if (!player.active()) player.start();
    } else if (command == "pause") {
        if (!argument.empty()) throw std::runtime_error("pause不需要参数");
        player.pause();
    } else if (command == "resume") {
        if (!argument.empty()) throw std::runtime_error("resume不需要参数");
        player.resume();
    } else if (command == "stop") {
        if (!argument.empty()) throw std::runtime_error("stop不需要参数");
        player.stop();
    } else if (command == "next") {
        if (!argument.empty()) throw std::runtime_error("next不需要参数");
        player.next(1);
    } else if (command == "prev") {
        if (!argument.empty()) throw std::runtime_error("prev不需要参数");
        player.next(-1);
    } else if (command == "intensity") {
        if (argument.empty()) throw std::runtime_error("用法：intensity 0..3");
        player.set_amplitude(intensity_value(argument));
    } else if (command == "color") {
        if (!ms::valid_color(argument)) throw std::runtime_error("颜色可选spectrum、warm、cool、aurora");
        player.set_color(argument);
    } else {
        throw std::runtime_error("未知命令：" + command);
    }
    std::cout << player.status() << '\n' << std::flush;
    return true;
}

// 即使终端没有输入，循环也持续轮询独立控制Socket上的命令记录。
int interactive(ms::Player& player) {
    const bool terminal = ::isatty(STDIN_FILENO) != 0;
    bool running = true;
    std::string pending;
    if (terminal) std::cout << "MusicSync交互模式；输入help查看命令。\nms> " << std::flush;
    while (running && !interrupted) {
        player.process_commands();
        pollfd input{STDIN_FILENO, POLLIN, 0};
        const int ready = ::poll(&input, 1, 100);
        if (ready < 0) {
            if (errno == EINTR) continue;
            throw std::runtime_error("等待终端输入失败");
        }
        if (ready == 0) continue;
        char buffer[4096];
        const ssize_t count = ::read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count < 0) {
            if (errno == EINTR) continue;
            throw std::runtime_error("读取终端输入失败");
        }
        if (count > 0) pending.append(buffer, size_t(count));
        if (count == 0 && !pending.empty() && pending.back() != '\n') pending.push_back('\n');
        size_t newline;
        while (running && (newline = pending.find('\n')) != std::string::npos) {
            const std::string line = pending.substr(0, newline);
            pending.erase(0, newline + 1);
            try {
                running = run_command(player, line);
            } catch (const std::exception& error) {
                std::cerr << "命令错误：" << error.what() << '\n';
            }
            if (terminal && running) std::cout << "ms> " << std::flush;
        }
        if (pending.size() > 4096) throw std::runtime_error("终端输入超过4096字节");
        if (count == 0) break;
    }
    player.stop();
    player.wait();
    return interrupted ? 130 : 0;
}
#endif
}

int main(int argc, char** argv) {
    try {
        // 不自动重启accept，使等待电脑音频连接时也可通过Ctrl+C退出。
        struct sigaction action{};
        action.sa_handler = on_signal;
        sigemptyset(&action.sa_mask);
        sigaction(SIGINT, &action, nullptr);
        sigaction(SIGTERM, &action, nullptr);
        if (argc == 2 && std::string(argv[1]) == "--help") { help(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--version") { version(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--analyze") return analyze_library();
        const bool audio = argc == 2 && std::string(argv[1]) == "--audio";
        if (argc != 1 && !audio) throw std::runtime_error("使用--analyze，或交互模式可选--audio");
#if !ENABLE_UI
        throw std::runtime_error("终端交互在编译时已关闭");
#elif !ENABLE_SOCKET_IO
        throw std::runtime_error("Socket通信在编译时已关闭");
#else
        ms::Options options;
        if (audio) options.audio_endpoint = "0.0.0.0:19090";
        options.inputs = music_files();
        ms::Player player(options);
        // 交互模式在加载默认曲目之前就连接数据和控制Socket。
        player.connect_outputs();
        player.load(0);
        std::cout << "已加载默认歌曲；输入play开始。\n" << player.status() << '\n' << std::flush;
        return interactive(player);
#endif
    } catch (const std::exception& error) {
        std::cerr << "错误：" << error.what() << '\n';
        return 1;
    }
}
