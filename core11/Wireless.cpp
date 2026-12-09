#include "Wireless.h"
#include "LAN.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#ifdef __SWITCH__
#include <switch.h>
#include <arpa/inet.h>
#include <unistd.h>
#else
#include <ws2tcpip.h>
#include <random>
#endif

namespace Core11::Wireless {
namespace {
std::unique_ptr<melonDS::LAN> radio;
std::future<std::unique_ptr<melonDS::LAN>> connecting;
Mode mode=Mode::Offline;
bool powered=false;
bool observedPacket=false;
std::string address, message;
#ifdef __SWITCH__
bool sockets=false;
#endif
extern "C" void GBAStationNDSStubLogLine(const char*) __attribute__((weak));
void log(const std::string& text) {
    if(GBAStationNDSStubLogLine) GBAStationNDSStubLogLine(("[nds-lan] "+text).c_str());
}
bool prepare() {
#ifdef __SWITCH__
    if(!sockets && R_FAILED(socketInitializeDefault())) {
        mode=Mode::Error; message="无法初始化 Switch 网络"; return false;
    }
    sockets=true;
#endif
    return true;
}
std::string localAddress() {
#ifdef __SWITCH__
    in_addr a{}; a.s_addr=gethostid(); return inet_ntoa(a);
#else
    char name[256]{};
    addrinfo hints{},*list=nullptr;
    hints.ai_family=AF_INET;
    std::string ip="127.0.0.1";
    if(gethostname(name,sizeof(name))==0 && getaddrinfo(name,nullptr,&hints,&list)==0) {
        for(auto* it=list;it;it=it->ai_next) {
            auto a=reinterpret_cast<const sockaddr_in*>(it->ai_addr)->sin_addr;
            if((ntohl(a.s_addr)>>24)!=127) {ip=inet_ntoa(a);break;}
        }
        freeaddrinfo(list);
    }
    return ip;
#endif
}
void fail(const char* why) { radio.reset();mode=Mode::Error;message=why;log(why); }
}
std::array<uint8_t,6> identity(const std::string& directory) {
    static std::array<uint8_t,6> mac{};
    if(mac[0]) return mac;
    const auto dir=std::filesystem::u8path(directory);
    const auto path=dir/"wireless-mac.bin";
    if(!directory.empty()) {
        std::ifstream file(path,std::ios::binary);
        if(file.read(reinterpret_cast<char*>(mac.data()),mac.size()) && mac[0]==0x02) return mac;
    }
#ifdef __SWITCH__
    randomGet(mac.data(),mac.size());
#else
    std::random_device random;
    for(auto& b:mac)b=static_cast<uint8_t>(random());
#endif
    mac[0]=0x02;
    if(!directory.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(dir,ec);
        std::ofstream file(path,std::ios::binary);
        file.write(reinterpret_cast<const char*>(mac.data()),mac.size());
    }
    return mac;
}
void leave() {
    if(connecting.valid())connecting.get();
    if(radio && mode==Mode::Searching)radio->EndDiscovery();
    radio.reset();observedPacket=false;mode=Mode::Offline;address.clear();message.clear();
}
void shutdown() {
    leave();powered=false;
#ifdef __SWITCH__
    if(sockets){socketExit();sockets=false;}
#endif
}
void host(const std::string& player) {
    leave();
    if(!prepare())return;
    radio=std::make_unique<melonDS::LAN>();
    if(!radio->StartHost(player.c_str(),2)){fail("建房失败，请检查网络或端口 7064");return;}
    address=localAddress();mode=Mode::Host;
    if(powered)radio->Begin(0);
        log(powered?"DS radio powered on":"waiting for DS radio power");
    log("hosting at "+address);
}
void search() {
    leave();
    if(!prepare())return;
    radio=std::make_unique<melonDS::LAN>();
    mode=Mode::Searching;
    if(!radio->StartDiscovery())message="房间搜索不可用，仍可输入房主地址";
}
void join(const std::string& ip,const std::string& player) {
    leave();
    if(!prepare())return;
    address=ip;mode=Mode::Connecting;log("connecting to "+ip);
    connecting=std::async(std::launch::async,[ip,player] {
        auto candidate=std::make_unique<melonDS::LAN>();
        if(!candidate->StartClient(player.c_str(),ip.c_str()))candidate.reset();
        return candidate;
    });
}
void poll() {
    if(mode==Mode::Connecting && connecting.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
        radio=connecting.get();
        if(!radio){fail("连接失败，请检查房主地址、网络和房间人数");return;}
        mode=Mode::Guest;
        if(powered)radio->Begin(0);
        log(powered?"DS radio powered on":"waiting for DS radio power");
        log("joined "+address);
    }
    if(!radio)return;
    radio->Process();
    if(mode==Mode::Guest) {
        for(const auto& p:radio->GetPlayerList())
            if(p.ID==0 && p.Status==melonDS::LAN::Player_Disconnected){fail("房主已断开连接");return;}
    }
}
Status status() {
    Status result{mode,address,message,{},{}};
    if(!radio)return result;
    if(mode==Mode::Searching) {
        for(const auto& [ip,r]:radio->GetDiscoveryList()) {
            in_addr a{};a.s_addr=htonl(ip);
            if(r.MaxPlayers==2 && r.NumPlayers<r.MaxPlayers)result.rooms.push_back({inet_ntoa(a),r.SessionName,r.NumPlayers,r.MaxPlayers});
        }
    } else {
        for(const auto& p:radio->GetPlayerList()) {
            if(p.Status==melonDS::LAN::Player_Host || p.Status==melonDS::LAN::Player_Client)
                result.players.push_back({p.ID,p.Name,p.IsLocalPlayer});
        }
    }
    return result;
}
melonDS::LAN* active() {return (mode==Mode::Host || mode==Mode::Guest)?radio.get():nullptr;}
int receive(uint8_t* data,uint64_t* timestamp) {
    auto* link=active();
    int length=link?link->RecvPacket(0,data,timestamp):0;
    if(length>0 && !observedPacket) {observedPacket=true;log("received first DS wireless frame ("+std::to_string(length)+" bytes)");}
    return length;
}
void power(bool on) {
    powered=on;
    if(auto* link=active()) {log(on?"DS radio powered on":"DS radio powered off");if(on)link->Begin(0);else link->End(0);}
}
}
namespace melonDS::Platform {
using Core11::Wireless::active;
void MP_Begin(void*) {Core11::Wireless::power(true);}
void MP_End(void*) {Core11::Wireless::power(false);}
int MP_SendPacket(u8* data,int len,u64 t,void*) {return active()?active()->SendPacket(0,data,len,t):0;}
int MP_RecvPacket(u8* data,u64* t,void*) {return Core11::Wireless::receive(data,t);}
int MP_SendCmd(u8* data,int len,u64 t,void*) {return active()?active()->SendCmd(0,data,len,t):0;}
int MP_SendReply(u8* data,int len,u64 t,u16 aid,void*) {return active()?active()->SendReply(0,data,len,t,aid):0;}
int MP_SendAck(u8* data,int len,u64 t,void*) {return active()?active()->SendAck(0,data,len,t):0;}
int MP_RecvHostPacket(u8* data,u64* t,void*) {return active()?active()->RecvHostPacket(0,data,t):0;}
u16 MP_RecvReplies(u8* data,u64 t,u16 aids,void*) {return active()?active()->RecvReplies(0,data,t,aids):0;}
}
