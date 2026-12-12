#pragma once
#include <cstdint>
#include <string>
#include <cstddef>

namespace Core11::Cast {
inline constexpr int screenWidth=256, screenHeight=192;
struct Status {
    std::string url;
    std::string error;
    bool connected = false;
};
void start();
void stop();
Status status();
void frame(const std::uint32_t* top,const std::uint32_t* bottom);
void startMicrophone();
Status microphoneStatus();
bool readMicrophone(std::int16_t* samples,std::size_t count);
}
