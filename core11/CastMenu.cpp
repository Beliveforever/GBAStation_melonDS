#include "CastMenu.h"
#include "Cast.h"
#include "qrcodegen.hpp"
#include "woplay/menus/menu_page_layout.hpp"
#include <memory>

namespace Core11 {
namespace {
using namespace gbastation::menus::layout;
constexpr auto blue=accent,secondary=muted;
struct Panel {
    enum class Page { Closed, Receivers, Browser, Microphone };
    Page page = Page::Closed;
    gbastation::resources::Fonts fonts;
    std::function<void()> resume;
    std::string qrUrl;
    bool setupMic = false;
    std::optional<qrcodegen::QrCode> qr;
    void back() { page=page==Page::Receivers?Page::Closed:Page::Receivers; }

    bool row(const Board& b, const char* id, float y, const char* title,
             const std::string& detail, const char* glyph) {
        const auto area = b.rect(14, y, b.width - 28, 75);
        const auto item = b.control(id, area);
        const auto icon = b.rect(31, y+17, 42, 42);
        b.draw.AddRectFilled(icon.min, icon.max, gbastation::menus::menuPalette().accentSoft, 11*b.scale);
        b.center(icon, 22, glyph, blue, fonts.icons);
        b.label(93, y+13, 21, title);
        b.label(93, y+45, 15, detail, secondary, b.width-154);
        b.label(b.width-46, y+26, 22, "›", secondary);
        return item.activated;
    }

    bool primaryAction(const Board& b, const char* id, float x, float y, float w, float h,
                       const char* label) {
        const auto area = b.rect(x,y,w,h);
        const auto item = b.control(id,area,primary);
        b.center(area,20,label,accent);
        return item.activated;
    }

    void drawQr(const Board& b, const std::string& url) {
        if (qrUrl != url) {
            qr = qrcodegen::QrCode::encodeText(url.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
            qrUrl = url;
        }
        constexpr float size = 154;
        const float cell = size / (qr->getSize()+8);
        const float left = b.width - size - 37;
        const auto paper = b.rect(left, 104, size, size);
        b.draw.AddRectFilled(paper.min, paper.max, IM_COL32_WHITE, 8*b.scale);
        for (int y=0; y<qr->getSize(); ++y)
            for (int x=0; x<qr->getSize(); ++x)
                if (qr->getModule(x,y))
                    b.draw.AddRectFilled(b.point(left+(x+4)*cell,104+(y+4)*cell),
                                         b.point(left+(x+5)*cell,104+(y+5)*cell), IM_COL32_BLACK);
    }

    void drawMicrophone(const Board& b,const Cast::Status& status,bool switchesMode) {
        if (status.url.empty()) {
            b.label(32,110,22,"把手机语音传给游戏");
            b.label(32,153,16,"手机和游戏设备连接同一 Wi-Fi，无需外网。",secondary);
            b.label(32,185,16,"首次使用实时语音请先扫码设置证书。发送录音可跳过安装。",secondary);
            if (!status.error.empty()) b.label(32,226,16,status.error,gold,b.width-64);
            if (primaryAction(b,"start_mic",32,279,b.width-64,51,
                              switchesMode?"切换到远程麦克风":"开启远程麦克风")) {
                Cast::startMicrophone();
                setupMic=true;
            }
            return;
        }
        const bool tls=!status.setupUrl.empty(), setup=tls&&setupMic;
        const auto& address=setup?status.setupUrl:status.url;
        const float textWidth=b.width-246;
        drawQr(b,address);
        b.label(32,107,22,setup?"首次设置与录音":tls?"实时说话":"导入录音");
        if (status.connected) b.label(264,111,16,"麦克风已连接",mint);
        if (setup) {
            b.label(32,146,16,"扫码下载证书，安装前请核对证书详情中的 SHA-256。",secondary,textWidth);
            for (int row=0;row<2;++row) {
                std::string line;
                for (int block=0;block<8;++block) {
                    if (block) line+="  ";
                    line+=status.fingerprint.substr(row*32+block*4,4);
                }
                b.label(32,179+row*26,16,line,ink);
            }
            b.label(32,236,15,"已信任此证书可直接切换到实时说话。",secondary,textWidth);
        } else {
            b.label(32,151,16,tls?"用手机浏览器扫码，允许麦克风后轻点「开始说话」。":
                    "实时服务启动失败，仍可扫码导入或重发录音。",secondary,textWidth);
            if(tls) b.label(32,184,16,"出现证书警告时，请返回首次设置并重新核对指纹。",secondary,textWidth);
            b.label(32,222,15,address,blue,textWidth);
        }
        if (tls && b.action("mic_mode",32,269,242,42,setup?"实时说话":"首次设置与录音",card,blue))
            setupMic=!setupMic;
#ifndef __SWITCH__
        if (b.action("copy_mic",288,269,162,42,"复制地址")) ImGui::SetClipboardText(address.c_str());
#endif
        const float half=(b.width-76)/2;
        if (b.action("stop_mic",32,326,half,50,"关闭麦克风",danger)) Cast::stop();
        if (primaryAction(b,"resume_mic",44+half,326,half,50,"返回游戏")) resume();
    }

    float height() const {
        switch(page) {
        case Page::Microphone:return 396;
        case Page::Browser:return 352;
        default:return 270;
        }
    }

    void draw(float scale) {
        Board b{scale, fonts.text};
        const auto state = Cast::status();
        const auto mic=Cast::microphoneStatus();
        b.box(b.rect(0,0,b.width,height()),card,20);
        if (b.action("cast_back", 14, 14, 46, 42, "‹")) { back(); return; }
        const auto title=page==Page::Receivers?"远程功能":page==Page::Microphone?"远程麦克风":
                         "浏览器接收";
        b.label(80, 14, 28, title);
#ifdef WOPLAY_CAST_3DS
        b.label(80,54,15,page==Page::Microphone?"Nintendo 3DS 麦克风":"Nintendo 3DS",secondary);
#else
        b.label(80,54,15,page==Page::Microphone?"Nintendo DS 麦克风":"Nintendo DS",secondary);
#endif
        b.draw.AddLine(b.point(14,85), b.point(b.width-14,85), line, scale);
        if (page == Page::Receivers) {
            if (row(b,"browser",98,"浏览器接收",state.url.empty()?"手机、平板或电脑 · 同一局域网":
                    state.connected?"已连接 · 可切换上下屏":"投屏已开启 · 等待连接",u8"\uE30C"))
                page = Page::Browser;
            if (row(b,"remote_mic",183,"远程麦克风",mic.connected?"已连接 · 等待语音":
                    "麦克风与历史语音",u8"\uE029")) page=Page::Microphone;
        } else if (page==Page::Microphone) {
            drawMicrophone(b,mic,!state.url.empty());
        } else if (state.url.empty()) {
            b.label(32,118,22,"浏览器可切换上下屏");
            b.label(32, 164, 16, "连接同一个局域网，扫描二维码或在浏览器输入地址。", secondary);
            if (!state.error.empty()) b.label(32, 219, 16, state.error, gold);
            if (primaryAction(b,"start",32,279,b.width-64,51,!mic.url.empty()?
                              "切换到浏览器接收":"开启浏览器投屏")) Cast::start();
        } else {
            drawQr(b, state.url);
            const float textWidth = b.width-246;
            b.label(32, 114, 22, state.connected?"接收设备已连接":"等待浏览器连接",state.connected?mint:blue);
            b.label(32, 161, 16, "扫码或打开地址，轻点「连接」。", secondary, textWidth);
            b.label(32, 198, 15, state.url, ink, textWidth);
#ifndef __SWITCH__
            if (b.action("copy",32,227,168,37,"复制地址")) ImGui::SetClipboardText(state.url.c_str());
#endif
            const float half = (b.width-76)/2;
            if (b.action("stop",32,282,half,50,"停止投屏",danger)) Cast::stop();
            if (primaryAction(b,"resume",44+half,282,half,50,"返回游戏")) resume();
        }
        b.finish(height());
    }
};
}

std::function<std::optional<gbastation::menus::CoreSubpage>()> castMenu(
    gbastation::menus::CoreActions& actions, const gbastation::resources::Fonts& fonts,
    std::function<void()> resume) {
    auto panel = std::make_shared<Panel>();
    panel->fonts = fonts;
    panel->resume = std::move(resume);
    actions.castScreen = [panel] { panel->page = Panel::Page::Receivers; };
    return [panel]() -> std::optional<gbastation::menus::CoreSubpage> {
        if (panel->page == Panel::Page::Closed) return {};
        return gbastation::menus::CoreSubpage{200+int(panel->page),"远程功能",
            [panel](float scale){ panel->draw(scale); }, [panel]{ panel->back(); },
            false,true,{900,panel->height()+32}};
    };
}
}
