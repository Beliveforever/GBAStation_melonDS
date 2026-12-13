#pragma once
#include <cstdint>
#include <string>
#include <cstddef>

namespace Core11::Cast {
#ifdef WOPLAY_CAST_3DS
inline constexpr int screenWidth=400, screenHeight=240;
#else
inline constexpr int screenWidth=256, screenHeight=192;
#endif
struct Status {
    std::string url;
    std::string error;
    bool connected = false;
    std::string setupUrl;
    std::string fingerprint;
};
void start();
void stop();
Status status();
void frame(const std::uint32_t* top,const std::uint32_t* bottom);
void startMicrophone();
Status microphoneStatus();
bool readMicrophone(std::int16_t* samples,std::size_t count);
}
