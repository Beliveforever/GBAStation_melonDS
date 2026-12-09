#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Core11::Wireless {
enum class Mode { Offline, Searching, Connecting, Host, Guest, Error };
struct Room { std::string address, name; unsigned players, capacity; };
struct Player { int id; std::string name; bool local; };
struct Status {
    Mode mode;
    std::string address, message;
    std::vector<Room> rooms;
    std::vector<Player> players;
};
Status status();
void search();
void host(const std::string& player);
void join(const std::string& address,const std::string& player);
void leave();
void poll();
void shutdown();
std::array<uint8_t,6> identity(const std::string& directory);
}
