#include "WirelessMenu.h"
#include "Wireless.h"
#include "woplay/menus/menu_page_layout.hpp"
#include <algorithm>
#include <memory>
#ifdef __SWITCH__
#include <switch.h>
#endif

namespace Core11 {
namespace {
using namespace gbastation::menus::layout;
using Wireless::Mode;
enum class Page { Hidden, Entry, Browse, Address, Lobby, Leave };

struct RoomMenu {
    gbastation::resources::Fonts fonts;
    std::function<void()> resume;
    std::string playerName;
    Page page=Page::Hidden;
    char address[16]{};
    ~RoomMenu() { if(Wireless::status().mode==Mode::Searching) Wireless::leave(); }
    void open() {
        auto mode=Wireless::status().mode;
        page=(mode==Mode::Host || mode==Mode::Guest || mode==Mode::Connecting)?Page::Lobby:Page::Entry;
    }
    void back() {
        switch(page) {
        case Page::Browse: Wireless::leave();page=Page::Entry;break;
        case Page::Address: page=Page::Browse;break;
        case Page::Leave: page=Page::Lobby;break;
        case Page::Lobby: page=Page::Hidden;break;
        default: page=Page::Hidden;break;
        }
    }
    void join(const std::string& ip) {Wireless::join(ip,playerName);page=Page::Lobby;}
    void draw(float scale) {
        Board b{scale,fonts.text};
        const auto status=Wireless::status();
        const float gap=12,w=(b.width-20-gap)/2;
        const float height=page==Page::Entry?250:page==Page::Address?260:page==Page::Leave?194:394;
        b.draw.AddRectFilled(b.point(0,0),b.point(b.width,height),IM_COL32(20,29,42,225),16*scale);
        if(b.action("back",10,12,44,42,"‹")) {back();return;}
        switch(page) {
        case Page::Entry:
            b.title("多人联机","两台设备连接同一局域网，在游戏中选择本地无线通信",65);
            b.badge(15,"尚未连接",false);
            for(int i=0;i<2;++i) {
                float x=10+i*(w+gap);
                auto item=b.control(i?"join":"create",b.rect(x,96,w,145));
                auto tile=b.rect(x+18,116,46,46);
                b.box(tile,card,10);b.center(tile,25,i?"→":"+",accent);
                b.label(x+80,120,23,i?"加入房间":"创建房间");
                b.label(x+18,185,17,i?"查找附近的房间，或输入房主地址":"开启房间，等待另一位玩家加入",muted);
                if(item.activated) {
                    if(i){Wireless::search();page=Page::Browse;}
                    else {Wireless::host(playerName);page=Page::Lobby;}
                }
            }
            b.finish(258);break;
        case Page::Browse: {
            b.title("加入房间","选择同一局域网中的 melonDS 房间",65);
            b.label(12,95,22,"附近的游戏房间");
            if(b.action("refresh",b.width-140,88,130,40,"刷新列表"))Wireless::search();
            auto bar=b.rect(10,143,b.width-20,35);b.box(bar,card,8);
            b.label(26,149,16,!status.message.empty()?status.message:status.rooms.empty()?"尚未发现房间，可手动输入地址":"选择房间即可加入",muted);
            ImGui::SetCursorScreenPos(b.point(10,190));
            if(ImGui::BeginChild("nearby_rooms",{(b.width-20)*scale,185*scale},ImGuiChildFlags_NavFlattened,
                                 ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollbar)) {
                Board list{scale,fonts.text};
                for(size_t i=0;i<=status.rooms.size();++i) {
                    const auto* r=i?&status.rooms[i-1]:nullptr;
                    float y=i*81.f+2;
                    auto item=list.control(r?r->address.c_str():"manual",list.rect(2,y,list.width-6,72));
                    auto tile=list.rect(17,y+12,48,48);list.box(tile,card,10);list.center(tile,23,r?"→":"+",accent);
                    list.label(82,y+7,21,r?r->name+" 的房间":"手动加入房间",ink,list.width-240);
                    list.label(82,y+39,16,r?r->address:"输入房主提供的 IPv4 地址",muted);
                    if(r)list.label(list.width-100,y+23,17,std::to_string(r->players)+" / 2",mint);
                    if(item.activated){if(r)join(r->address);else page=Page::Address;}
                }
                list.finish((status.rooms.size()+1)*81.f);
            }
            ImGui::EndChild();b.finish(385);break;
        }
        case Page::Address:
            b.title("手动加入房间","输入房主房间页面上显示的 IPv4 地址",65);
#ifdef __SWITCH__
            if(b.action("address",10,105,b.width-20,62,address[0]?address:"输入房主地址")) {
                SwkbdConfig keyboard{};
                if(R_SUCCEEDED(swkbdCreate(&keyboard,0))) {
                    swkbdConfigMakePresetDefault(&keyboard);
                    swkbdConfigSetInitialText(&keyboard,address);
                    swkbdConfigSetStringLenMax(&keyboard,15);
                    swkbdConfigSetGuideText(&keyboard,"IPv4");
                    swkbdShow(&keyboard,address,sizeof(address));
                    swkbdClose(&keyboard);
                }
            }
#else
            ImGui::SetCursorScreenPos(b.point(20,113));ImGui::SetNextItemWidth((b.width-40)*scale);
            ImGui::InputTextWithHint("##ip","192.168.1.10",address,sizeof(address),ImGuiInputTextFlags_CharsDecimal);
#endif
            ImGui::BeginDisabled(!address[0]);
            if(b.action("connect",10,200,b.width-20,52,"加入房间",primary))join(address);
            ImGui::EndDisabled();b.finish(265);break;
        case Page::Lobby: {
            bool host=status.mode==Mode::Host, connected=host || status.mode==Mode::Guest;
            b.title(host?"我的房间":"加入的房间",connected?"双方返回游戏后，在游戏内进入本地无线模式":status.mode==Mode::Error?"可返回联机菜单重新连接":"正在建立局域网连接",65);
            b.badge(15,host?"房间开启":connected?"已连接":status.mode==Mode::Connecting?"连接中":"连接失败",connected);
            for(int i=0;i<2;++i) {
                float x=10+i*(w+gap);b.box(b.rect(x,90,w,78));
                b.label(x+15,100,16,i?"房间状态":"房间 IP 地址",muted);
                b.label(x+15,130,18,i?(!status.message.empty()?status.message:!connected?"正在连接":status.players.size()==2?"双方已连接":"等待玩家加入"):status.address,ink,w-25);
            }
            b.label(10,188,17,"玩家列表",muted);
            for(int i=0;i<2;++i) {
                float x=10+i*(w+gap);b.box(b.rect(x,220,w,90));
                auto p=std::find_if(status.players.begin(),status.players.end(),[i](const auto& player){return player.id==i;});
                b.label(x+15,233,21,i?"P2":"P1 · 房主");
                b.label(x+15,271,17,p==status.players.end()?"等待加入":p->name+(p->local?" · 本机":""),p==status.players.end()?muted:mint);
            }
            if(connected) {
                if(b.action("leave",10,334,w,50,"离开房间",danger))page=Page::Leave;
                if(b.action("play",10+w+gap,334,w,50,"返回游戏",primary))resume();
            } else if(b.action("cancel",10,334,b.width-20,50,"返回联机菜单")){Wireless::leave();page=Page::Entry;}
            b.finish(395);break;
        }
        case Page::Leave:
            b.title("离开房间","离开后，当前游戏的本地无线连接将会中断",65);
            if(b.action("stay",10,120,w,52,"留在房间"))page=Page::Lobby;
            if(b.action("confirm",10+w+gap,120,w,52,"离开房间",danger)){Wireless::leave();page=Page::Entry;}
            b.finish(198);break;
        default:break;
        }
    }
};
}

std::function<std::optional<gbastation::menus::CoreSubpage>()> wirelessMenu(
    gbastation::menus::CoreActions& actions,const gbastation::resources::Fonts& fonts,std::string name,std::function<void()> resume) {
    auto state=std::make_shared<RoomMenu>();state->fonts=fonts;
    if(name.size()>31) {
        size_t end=31;
        while(end && (static_cast<unsigned char>(name[end])&0xc0)==0x80)--end;
        name.resize(end);
    }
    state->playerName=name.empty()?"WoPlay":std::move(name);
    state->resume=std::move(resume);
    actions.multiplayer=[state]{state->open();};
    return [state]()->std::optional<gbastation::menus::CoreSubpage>{
        Wireless::poll();
        if(state->page==Page::Hidden)return {};
        return gbastation::menus::CoreSubpage{100+int(state->page),"局域网联机",
            [state](float scale){state->draw(scale);},[state]{state->back();},false,true,{1000,state->page==Page::Entry?315.f:state->page==Page::Address?292.f:state->page==Page::Leave?226.f:426.f}};
    };
}
}
