/* 可选网络音频客户端：两个业务Socket不变，只有--audio才创建本连接。 */
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace ms {
class RemoteAudio {
public:
    explicit RemoteAudio(const std::string& endpoint);
    ~RemoteAudio();
    RemoteAudio(const RemoteAudio&) = delete;
    RemoteAudio& operator=(const RemoteAudio&) = delete;
    void load(const std::vector<float>& pcm);
    uint64_t command(uint32_t operation);
private:
    int fd_ = -1;
};
}
