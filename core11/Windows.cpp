#define SDL_MAIN_HANDLED
#include "Cast.h"
#include <SDL.h>
#include <SDL_syswm.h>
#include "nds_stub/NdsCheatDatabase.hpp"
#include "Session.h"
#include "native_game.h"
#include "windows_glass.hpp"
#include "woplay/common/input_binding.hpp"
#include <map>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace beiklive::nds_stub {
void appendStubLog(const char* format, ...) {
    va_list args;
    va_start(args,format);
    char message[1024]{};
    std::vsnprintf(message,sizeof(message),format,args);
    woplay_core_log(2,"melonds",message);
    va_end(args);
}
}
namespace {
using beiklive::nds_stub::NdsCheatItem;
int setting(const char* key,int fallback) {
    return std::atoi(wo_option(key,std::to_string(fallback).c_str()));
}
enum class DisplayFilter { None, Scanlines, Grayscale, LCD, CRT, Dot, Smooth, Sharp, Warm };
void uploadScreen(SDL_Texture* texture,const uint32_t* source,DisplayFilter filter) {
    constexpr int width=256,height=192;
    if(filter==DisplayFilter::None){
        SDL_UpdateTexture(texture,nullptr,source,width*sizeof(uint32_t));
        return;
    }
    void* target=nullptr;
    int pitch=0;
    if(SDL_LockTexture(texture,nullptr,&target,&pitch)!=0)return;
    for(int y=0;y<height;++y){
        auto* row=reinterpret_cast<uint32_t*>(static_cast<Uint8*>(target)+y*pitch);
        for(int x=0;x<width;++x){
            const auto rgb=source[y*width+x];
            if(filter==DisplayFilter::Grayscale){
                const auto luminance=(77*((rgb>>16)&255)+150*((rgb>>8)&255)+29*(rgb&255))>>8;
                row[x]=luminance*0x010101;
            }else if(filter==DisplayFilter::Scanlines)row[x]=(y&1)?(rgb&0x00fefefe)>>1:rgb;
            else {
                const auto p=source+y*width+x;
                auto channel=[&](int shift){
                    int v=(rgb>>shift)&255;
                    if(filter==DisplayFilter::Smooth || filter==DisplayFilter::Sharp){
                        auto read=[&](int offset){return int((p[offset]>>shift)&255);};
                        const int average=(read(x?-1:0)+read(x+1<width?1:0)+read(y?-width:0)+read(y+1<height?width:0))/4;
                        v+=filter==DisplayFilter::Smooth?(average-v)/2:(v-average)/2;
                    }else if(filter==DisplayFilter::LCD)v=v*((x%3==shift/8)?100:83)/100;
                    else if(filter==DisplayFilter::Dot && (x+y)%2)v=v*3/4;
                    else if(filter==DisplayFilter::CRT){
                        const int dx=x-128,dy=y-96;
                        v=v*((y%2?82:106)-(dx*dx+dy*dy)/960)/100;
                    }else if(filter==DisplayFilter::Warm)v=v*(shift==16?106:shift==8?96:80)/100;
                    return uint32_t(std::clamp(v,0,255))<<shift;
                };
                row[x]=channel(16)|channel(8)|channel(0);
            }
        }
    }
    SDL_UnlockTexture(texture);
}
struct Panel { int screen, x, y, w, h; };
std::vector<Panel> layout(const std::string& mode,int gap) {
    Panel top{0,0,0,256,192}, bottom{1,0,0,256,192};
    if(mode=="top") return {top};
    if(mode=="bottom") return {bottom};
    if(mode=="vertical") bottom.y=192+std::max(-191,gap);
    else if(mode=="horizontal") bottom.x=256+std::max(-255,gap);
    else {
        const int side=512+gap;
        Panel large{mode=="priority_bottom"?1:0,0,0,512,384};
        if(mode=="hybrid") return {large,{0,side,0,256,192},{1,side,192,256,192}};
        return {large,{1-large.screen,side,96,256,192}};
    }
    return {top,bottom};
}
struct View {
    const std::vector<Panel>& panels;
    int rotation,width=0,height=0;
    double scale,cx,cy;
    View(const std::vector<Panel>& p,int turns,bool integer,int w,int h,bool custom):panels(p),rotation(turns) {
        for(auto r:p) {width=std::max(width,r.x+r.w);height=std::max(height,r.y+r.h);}
        if (custom) {width=turns%2?720:1280; height=turns%2?1280:720; integer=false;}
        scale=std::min(double(w)/(turns%2?height:width),double(h)/(turns%2?width:height));
        if(integer && scale>=1) scale=std::floor(scale);
        cx=w*.5;cy=h*.5;
    }
    void rotate(double& x,double& y,int n) const {
        for(int i=0;i<n;++i) {double old=x;x=-y;y=old;}
    }
    SDL_FRect rect(Panel p) const {
        double x=p.x+p.w*.5-width*.5,y=p.y+p.h*.5-height*.5;
        rotate(x,y,rotation);
        return {float(cx+(x-p.w*.5)*scale),float(cy+(y-p.h*.5)*scale),float(p.w*scale),float(p.h*scale)};
    }
    void touch(int mouseX,int mouseY) const {
        double x=(mouseX-cx)/scale,y=(mouseY-cy)/scale;
        rotate(x,y,(4-rotation)%4);
        x+=width*.5;y+=height*.5;
        for(auto it=panels.rbegin();it!=panels.rend();++it) {
            const auto& p=*it;
            if(x<p.x || y<p.y || x>=p.x+p.w || y>=p.y+p.h) continue;
            if(p.screen==1) { Core11::Touch(int((x-p.x)*256/p.w),int((y-p.y)*192/p.h));return; }
            break;
        }
        Core11::Touch(-1,-1);
    }
};
struct DesktopControls {
    enum Action { Menu=12, Save, Load, Lid, Microphone, Swap, Count };
    std::array<std::string, Count> bindings;
    std::array<bool, Count> previous{};
    void reload() {
        static const char* const names[]{"a","b","select","start","right","left","up","down","r","l","x","y",
                                         "menu","save","load","lid","microphone","swap"};
        static const char* const defaults[]{"A|Key:X","B|Key:Z","Minus|Key:RightShift","Plus|Key:Enter",
            "Right|LStickRight|Key:RightArrow","Left|LStickLeft|Key:LeftArrow","Up|LStickUp|Key:UpArrow","Down|LStickDown|Key:DownArrow",
            "R|Key:W","L|Key:Q","X|Key:S","Y|Key:A","ZR+ZL|Key:F2","Key:F5","Key:F8","Key:L","Key:M","None"};
        for (size_t i=0; i<bindings.size(); ++i)
            bindings[i]=wo_option((std::string("desktop.input.")+names[i]).c_str(),defaults[i]);
    }
    static bool down(std::string_view token, SDL_GameController* pad) {
        if (token.substr(0,4)=="Key:") {
            static const std::map<std::string_view,const char*> aliases{
                {"LeftArrow","Left"},{"RightArrow","Right"},{"UpArrow","Up"},{"DownArrow","Down"},
                {"Enter","Return"},{"LeftCtrl","Left Ctrl"},{"RightCtrl","Right Ctrl"},
                {"LeftShift","Left Shift"},{"RightShift","Right Shift"},{"LeftAlt","Left Alt"},{"RightAlt","Right Alt"}};
            static std::map<std::string,SDL_Scancode,std::less<>> cache;
            auto name=token.substr(4);
            auto it=cache.find(name);
            if (it==cache.end()) {
                auto alias=aliases.find(name);
                it=cache.emplace(std::string(name),SDL_GetScancodeFromName(
                    alias==aliases.end()?std::string(name).c_str():alias->second)).first;
            }
            return it->second!=SDL_SCANCODE_UNKNOWN && SDL_GetKeyboardState(nullptr)[it->second];
        }
        if (!pad) return false;
        static const std::map<std::string_view,SDL_GameControllerButton> buttons{
            {"A",SDL_CONTROLLER_BUTTON_B},{"B",SDL_CONTROLLER_BUTTON_A},{"X",SDL_CONTROLLER_BUTTON_Y},
            {"Y",SDL_CONTROLLER_BUTTON_X},{"L",SDL_CONTROLLER_BUTTON_LEFTSHOULDER},{"R",SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},
            {"Up",SDL_CONTROLLER_BUTTON_DPAD_UP},{"Down",SDL_CONTROLLER_BUTTON_DPAD_DOWN},{"Left",SDL_CONTROLLER_BUTTON_DPAD_LEFT},
            {"Right",SDL_CONTROLLER_BUTTON_DPAD_RIGHT},{"Plus",SDL_CONTROLLER_BUTTON_START},{"Minus",SDL_CONTROLLER_BUTTON_BACK},
            {"StickL",SDL_CONTROLLER_BUTTON_LEFTSTICK},{"StickR",SDL_CONTROLLER_BUTTON_RIGHTSTICK}};
        auto button=buttons.find(token);
        if (button!=buttons.end()) return SDL_GameControllerGetButton(pad,button->second);
        static const std::map<std::string_view,std::pair<SDL_GameControllerAxis,int>> axes{
            {"ZL",{SDL_CONTROLLER_AXIS_TRIGGERLEFT,1}},{"ZR",{SDL_CONTROLLER_AXIS_TRIGGERRIGHT,1}},
            {"LStickUp",{SDL_CONTROLLER_AXIS_LEFTY,-1}},{"LStickDown",{SDL_CONTROLLER_AXIS_LEFTY,1}},
            {"LStickLeft",{SDL_CONTROLLER_AXIS_LEFTX,-1}},{"LStickRight",{SDL_CONTROLLER_AXIS_LEFTX,1}},
            {"RStickUp",{SDL_CONTROLLER_AXIS_RIGHTY,-1}},{"RStickDown",{SDL_CONTROLLER_AXIS_RIGHTY,1}},
            {"RStickLeft",{SDL_CONTROLLER_AXIS_RIGHTX,-1}},{"RStickRight",{SDL_CONTROLLER_AXIS_RIGHTX,1}}};
        auto axis=axes.find(token);
        return axis!=axes.end() && SDL_GameControllerGetAxis(pad,axis->second.first)*axis->second.second>16000;
    }
    bool held(size_t i, SDL_GameController* pad) const {
        return !gbastation::input_binding::heldChord(bindings[i],[&](auto token){return down(token,pad);}).empty();
    }
    bool pressed(Action action, SDL_GameController* pad) {
        const bool active=held(action,pad);
        const bool edge=active && !previous[action];
        previous[action]=active;
        return edge;
    }
    unsigned mask(SDL_GameController* pad) const {
        unsigned result=0xfff;
        for (unsigned i=0;i<Menu;++i) if (held(i,pad)) result &= ~(1u<<i);
        return result;
    }
};
std::string firmware(const char* name) {
    auto path=fs::u8path(wo_nds_firmware(name));
    return fs::is_regular_file(path)?path.u8string():std::string();
}
}
extern "C" void GBAStationNDSStubLogLine(const char* line) { woplay_core_log(2,"melonds",line); }
int main() {
    if(!wo_open_game("melonds")) return 1;
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS,"permonitorv2");
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMECONTROLLER)<0) {wo_finish(SDL_GetError());return 1;}
    Core11::Settings options;
    options.wirelessIdentityDirectory=(fs::u8path(wo_module_dir()).parent_path().parent_path()/"config/cores/melonds").u8string();
    DesktopControls controls;
    controls.reload();
    auto readOptions=[&]{
    options.bios7=firmware("bios7.bin");options.bios9=firmware("bios9.bin");options.firmware=firmware("firmware.bin");
    options.dldiImage=setting("core.melonds_dldi_enabled",0)?wo_option("core.melonds_dldi_path",""):"";
    options.jit=setting("core.melonds_jit_enabled",1);
    options.fastmem=setting("core.melonds_jit_fast_memory",1);
    options.branch=setting("core.melonds_jit_branch",1);options.literal=setting("core.melonds_jit_literal",1);
    options.blockSize=setting("core.melonds_jit_block_size",32);options.language=setting("core.melonds_firmware_language",-1);
    options.directBoot=setting("core.melonds_direct_boot",1);
    };
    readOptions();
    auto stem=fs::u8path(wo_rom()).stem().u8string();
    auto save=(fs::u8path(wo_save_dir())/fs::u8path(stem+".sav")).u8string();
    auto stateFile=[&](int slot){return (fs::u8path(wo_state_dir())/fs::u8path(stem+".ss"+std::to_string(slot))).u8string();};
    auto panels=layout(wo_option("ndsScreenLayout","priority_top"),setting("ndsScreenGap",0));
    int rotation=setting("ndsScreenOrientation",0)/90;
    bool integer=setting("ndsIntegerScale",1);
    bool custom=false;
    auto* window=SDL_CreateWindow(wo_title(),SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,900,660,SDL_WINDOW_RESIZABLE);
    auto* renderer=window?SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED):nullptr;
    if(!renderer && window) renderer=SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
    SDL_Texture* screens[2]{};
    for(auto& screen:screens) if(renderer) screen=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB888,SDL_TEXTUREACCESS_STREAMING,256,192);
    std::string error;
    if(!screens[0] || !screens[1]) error=SDL_GetError();
    else if(!Core11::Load(options,wo_rom(),save)) error=Core11::LastError();
    else wo_game_loaded();
    SDL_AudioSpec audio{}; audio.freq=32823;audio.format=AUDIO_S16SYS;audio.channels=2;audio.samples=512;
    auto out=SDL_OpenAudioDevice(nullptr,0,&audio,nullptr,0);
    if(out) SDL_PauseAudioDevice(out,0);
    SDL_AudioDeviceID mic=0;
    SDL_GameController* pad=nullptr;
    int slot=0;bool running=error.empty(),closed=false;
    auto caption=[&](const std::string& status){ SDL_SetWindowTitle(window,(std::string(wo_title())+" | "+status).c_str()); };
    auto cheats=beiklive::nds_stub::LoadUsrCheatDatForRom(wo_rom());
    beiklive::nds_stub::LoadLocalCheats(cheats.items);
    auto updateCheats=[&]{
        std::vector<Core11::Cheat> active;
        for(const auto& item:cheats.items)if(item.type==NdsCheatItem::Type::Code && item.enabled)
            active.push_back({item.name,item.words});
        Core11::Cheats(active);
    };
    updateCheats();
    DisplayFilter displayFilter=DisplayFilter::None;
    Uint32 fpsStart=SDL_GetTicks(),fpsFrames=0;
    bool showFps=false;
    Uint32 measuredFps=0;
    std::string loadedOverlay;
    SDL_Texture* overlay=nullptr;
    auto updateDisplay=[&]{
        const bool enableFilter=setting("display.shader.enabled",0)!=0;
        const std::string_view preset=wo_option("desktop.filter.preset","scanlines");
        displayFilter=!enableFilter?DisplayFilter::None:preset=="grayscale"?DisplayFilter::Grayscale:
            preset=="lcd"?DisplayFilter::LCD:preset=="crt"?DisplayFilter::CRT:preset=="dot"?DisplayFilter::Dot:
            preset=="smooth"?DisplayFilter::Smooth:preset=="sharp"?DisplayFilter::Sharp:
            preset=="warm"?DisplayFilter::Warm:DisplayFilter::Scanlines;
        const auto sampling=std::string_view(wo_option("display.filter","nearest"))=="linear"?SDL_ScaleModeLinear:SDL_ScaleModeNearest;
        for(auto* texture:screens)if(texture)SDL_SetTextureScaleMode(texture,sampling);
        const bool fps=setting("display.showFps",0)!=0;
        if(fps!=showFps){fpsStart=SDL_GetTicks();fpsFrames=0;showFps=fps;measuredFps=0;}
        rotation=setting("ndsScreenOrientation",0)/90;
        std::string mode=wo_option("ndsScreenLayout","priority_top");
        custom=mode=="custom";
        integer=!custom && setting("ndsIntegerScale",1);
        const bool swap=std::string(wo_option("ndsSwapScreens","false"))=="true";
        for(int i=0;i<2;++i) {
            const int alpha=custom?std::clamp(setting(i?"ndsBottomOpacity":"ndsTopOpacity",100),0,100):100;
            SDL_SetTextureBlendMode(screens[i^int(swap)],alpha==100?SDL_BLENDMODE_NONE:SDL_BLENDMODE_BLEND);
            SDL_SetTextureAlphaMod(screens[i^int(swap)],Uint8(alpha*255/100));
        }
        panels=layout(mode,setting("ndsScreenGap",0));
        if(custom){
            panels.clear();
            for(int i=0;i<2;++i){
                const std::string prefix=i?"ndsBottom":"ndsTop";
                auto number=[&](const char* suffix,const char* fallback){
                    return std::atof(wo_option((prefix+suffix).c_str(),fallback));
                };
                const int w=int(std::lround(256*number("Scale","1")));
                const int h=int(std::lround(w*0.75/number("Aspect","1")));
                const int cx=rotation%2?360:(i?928:352), cy=rotation%2?(i?736:544):360;
                panels.push_back({i,cx+int(number("OffsetX","0"))-w/2,cy+int(number("OffsetY","0"))-h/2,w,h});
            }
        }
        if(swap) for(auto& panel:panels) panel.screen^=1;
        const std::string path=std::string(wo_option("overlayEnabled","false"))=="true"?wo_option("overlayPath",""):"";
        if(path!=loadedOverlay){
            SDL_DestroyTexture(overlay);overlay=nullptr;
            if(!path.empty()){
                std::string decodeError;
                auto png=gbastation::resources::loadImageFile(path,decodeError);
                if(png){
                    overlay=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,png.width,png.height);
                    if(overlay){SDL_UpdateTexture(overlay,nullptr,png.rgba.data(),png.width*4);SDL_SetTextureBlendMode(overlay,SDL_BLENDMODE_BLEND);}
                }else woplay_core_log(3,"overlay",decodeError.c_str());
            }
            loadedOverlay=path;
        }
    };
    auto paint=[&]{
        int w,h;SDL_GetWindowSize(window,&w,&h);
        View view(panels,rotation,integer,std::max(1,w),std::max(1,h),custom);
        SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);
        const bool below=std::string_view(wo_option("overlayLayer","above"))=="below";
        const SDL_FRect overlayRect{0,0,float(w),float(h)};
        if(overlay&&below)SDL_RenderCopyF(renderer,overlay,nullptr,&overlayRect);
        for(auto p:panels){auto rect=view.rect(p);SDL_RenderCopyExF(renderer,screens[p.screen],nullptr,&rect,rotation*90,nullptr,SDL_FLIP_NONE);}
        if(overlay&&!below)SDL_RenderCopyF(renderer,overlay,nullptr,&overlayRect);
    };
    updateDisplay();
    const auto saveState=[&](int slot){
        const auto path=stateFile(slot);
        if(!Core11::SaveState(path))return false;
        const auto preview=path+".bmp";
        const auto temporary=preview+".tmp";
        constexpr int width=256,height=192;
        auto surface=std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)>(
            SDL_CreateRGBSurfaceWithFormat(0,width,2*height,32,SDL_PIXELFORMAT_ARGB8888),SDL_FreeSurface);
        std::error_code error;
        const auto top=Core11::GetScreen(0).pixels;
        const auto bottom=Core11::GetScreen(1).pixels;
        if(surface&&top&&bottom){
            for(int y=0;y<height*2;++y){
                const auto source=(y<height?top:bottom)+width*(y%height);
                auto* row=reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(surface->pixels)+y*surface->pitch);
                std::transform(source,source+width,row,[](uint32_t pixel){return pixel|0xFF000000u;});
            }
            if(SDL_SaveBMP(surface.get(),temporary.c_str())==0&&
               MoveFileExW(fs::u8path(temporary).c_str(),fs::u8path(preview).c_str(),MOVEFILE_REPLACE_EXISTING))return true;
        }
        fs::remove(fs::u8path(temporary),error);
        fs::remove(fs::u8path(preview),error);
        return true;
    };
    if(running) caption("Esc / F1 游戏菜单");
    const double period=double(SDL_GetPerformanceFrequency())/59.8261;
    double next=double(SDL_GetPerformanceCounter());
    while(running) {
        SDL_Event event;
        while(SDL_PollEvent(&event)) {
            if(event.type==SDL_QUIT) running=false;
            if(event.type==SDL_CONTROLLERDEVICEADDED && !pad) pad=SDL_GameControllerOpen(event.cdevice.which);
            if(event.type==SDL_CONTROLLERDEVICEREMOVED && pad && !SDL_GameControllerGetAttached(pad)){ SDL_GameControllerClose(pad);pad=nullptr; }
            if(controls.pressed(DesktopControls::Menu,pad) || (event.type==SDL_KEYDOWN && !event.key.repeat &&
                (event.key.keysym.sym==SDLK_ESCAPE || event.key.keysym.sym==SDLK_F1)) ||
                (event.type==SDL_CONTROLLERBUTTONDOWN && event.cbutton.button==SDL_CONTROLLER_BUTTON_GUIDE)){
                Core11::Touch(-1,-1);Core11::Keys(0xfff);
                if(out) SDL_ClearQueuedAudio(out);
                if(mic){SDL_CloseAudioDevice(mic);mic=0;Core11::Microphone(nullptr,0);}
                wo_game_frame(0);
                using namespace gbastation::menus;
                woplay::PauseCallbacks callbacks;
                callbacks.ndsScreens={Core11::GetScreen(0).pixels,Core11::GetScreen(1).pixels};
                callbacks.redraw=paint;
                callbacks.settingsChanged=[&]{ updateDisplay(); controls.reload(); };
                callbacks.rotation=[&]{return rotation;};
                callbacks.configure=[&](CoreActions& actions){
                    actions.capacity=[](SlotGroup g){return g==SlotGroup::Manual?10:0;};
                    actions.state=[&](SlotGroup,int i){StateSlot entry;entry.occupied=fs::is_regular_file(fs::u8path(stateFile(i-1)));return entry;};
                    actions.statePreviewPath=[&](SlotGroup,int i){return stateFile(i-1)+".bmp";};
                    actions.command=[&](CoreCommand cmd,SlotGroup,int i){
                        if(cmd==CoreCommand::SaveState) saveState(i-1);
                        if(cmd==CoreCommand::LoadState) Core11::LoadState(stateFile(i-1));
                        if(cmd==CoreCommand::DeleteState){
                            fs::remove(fs::u8path(stateFile(i-1)));
                            std::error_code error;
                            fs::remove(fs::u8path(stateFile(i-1)+".bmp"),error);
                        }
                    };
                    actions.addLocalCode=[&](const std::string& name,const std::string& code){
                        return beiklive::nds_stub::AddLocalCheat(cheats.items,name,code);
                    };
                    actions.cheats=[&]{
                        std::vector<CheatEntry> entries;
                        for(const auto& item:cheats.items)
                            entries.push_back({item.name,item.enabled,{},false,item.local,item.depth,
                                               item.type==NdsCheatItem::Type::Category});
                        return entries;
                    };
                    actions.toggleCheat=[&](int index){
                        auto& item=cheats.items.at(index);
                        if(item.type!=NdsCheatItem::Type::Code)return;
                        item.enabled=!item.enabled;
                        if(item.enabled && item.versionGroup>=0) for(auto& other:cheats.items)
                            if(!other.local && other.versionGroup!=item.versionGroup) other.enabled=false;
                        if(item.local && !beiklive::nds_stub::SaveLocalCheats(cheats.items))item.enabled=!item.enabled;
                        updateCheats();
                    };
                };
                SDL_SysWMinfo wm{};
                SDL_VERSION(&wm.version);
                if (!SDL_GetWindowWMInfo(window,&wm)) continue;
                const auto hwnd=wm.info.win.window;
                RECT bounds{};
                POINT origin{};
                GetClientRect(hwnd,&bounds);
                ClientToScreen(hwnd,&origin);
                CoreCommand command=CoreCommand::Resume;
                try {
                    paint();
                    gbastation::resources::Image snapshot;
                    if(SDL_GetRendererOutputSize(renderer,&snapshot.width,&snapshot.height)==0 &&
                       snapshot.width>0 && snapshot.height>0) {
                        snapshot.rgba.resize(size_t(snapshot.width)*snapshot.height*4);
                        if(SDL_RenderReadPixels(renderer,nullptr,SDL_PIXELFORMAT_RGBA32,
                                                snapshot.rgba.data(),snapshot.width*4)!=0)
                            snapshot={};
                    }
                    if(!snapshot) snapshot=woplay::captureGameWindow(hwnd);
                    command=woplay::windowsGlass(origin.x,origin.y,bounds.right,bounds.bottom,snapshot,callbacks);
                } catch (const std::exception& failure) {
                    woplay_core_log(3,"menu",failure.what());
                    caption(failure.what());
                }
                if(command==CoreCommand::Exit) running=false;
                if(command==CoreCommand::Restart || command==CoreCommand::Reset){
                    Core11::Stop();readOptions();
                    running=Core11::Load(options,wo_rom(),save);
                    if(!running) error=Core11::LastError();
                }
                next=double(SDL_GetPerformanceCounter());continue;
            }
            if(event.type==SDL_KEYDOWN && !event.key.repeat) {
                auto key=event.key.keysym.sym;
                if(key>=SDLK_0 && key<=SDLK_9) {slot=int(key-SDLK_0);caption("槽位 "+std::to_string(slot));}
            }
            if(controls.pressed(DesktopControls::Swap,pad)){
                const bool swapped=std::string(wo_option("ndsSwapScreens","false"))=="true";
                if(wo_save_option("ndsSwapScreens",swapped?"false":"true",0))updateDisplay();
            }
            if(controls.pressed(DesktopControls::Save,pad)) caption(saveState(slot)?"存档成功":"存档失败");
            if(controls.pressed(DesktopControls::Load,pad)) caption(Core11::LoadState(stateFile(slot))?"读档成功":"读档失败");
            if(controls.pressed(DesktopControls::Lid,pad)) {closed=!closed;Core11::Lid(closed);}
            if(controls.pressed(DesktopControls::Microphone,pad) && !mic) {auto mono=audio;mono.freq=44100;mono.channels=1;mic=SDL_OpenAudioDevice(nullptr,1,&mono,nullptr,0);if(mic)SDL_PauseAudioDevice(mic,0);}
            if(mic && (!controls.held(DesktopControls::Microphone,pad) ||
                (event.type==SDL_WINDOWEVENT && event.window.event==SDL_WINDOWEVENT_FOCUS_LOST))) {
                SDL_CloseAudioDevice(mic);mic=0;Core11::Microphone(nullptr,0);
            }
        }
        if(!running) break;
        int w,h,x,y;SDL_GetWindowSize(window,&w,&h);
        View view(panels,rotation,integer,std::max(1,w),std::max(1,h),custom);
        if(SDL_GetMouseState(&x,&y)&SDL_BUTTON_LMASK) view.touch(x,y);else Core11::Touch(-1,-1);
        Core11::Keys(controls.mask(pad));
        std::array<int16_t,4096> samples;
        constexpr int remoteMicSamples=737;
        if(Core11::Cast::readMicrophone(samples.data(),remoteMicSamples))
            Core11::Microphone(samples.data(),remoteMicSamples);
        else if(mic){auto bytes=SDL_DequeueAudio(mic,samples.data(),1800);Core11::Microphone(samples.data(),int(bytes/2));}
        else Core11::Microphone(nullptr,0);
        if(!Core11::Run()) break;
        wo_game_frame(1);
        Core11::Cast::frame(Core11::GetScreen(0).pixels,Core11::GetScreen(1).pixels);
        int frames=Core11::Audio(samples.data(),int(samples.size()/2));
        if(out && frames>0 && SDL_GetQueuedAudioSize(out)<32823*4/8) SDL_QueueAudio(out,samples.data(),frames*4);
        SDL_RenderClear(renderer);
        for(int i=0;i<2;++i) if(auto pixels=Core11::GetScreen(i).pixels) uploadScreen(screens[i],pixels,displayFilter);
        paint();
        if(showFps){
            ++fpsFrames;
            const Uint32 now=SDL_GetTicks(),elapsed=now-fpsStart;
            if(elapsed>=1000){
                measuredFps=std::min(999u,(1000*fpsFrames+elapsed/2)/elapsed);
                fpsStart=now;fpsFrames=0;
            }
            if(measuredFps){
                constexpr unsigned glyphs[]={0x7b6f,0x2492,0x73e7,0x73cf,0x5bc9,0x79cf,
                    0x79ef,0x7249,0x7bef,0x7bcf,0x79a4,0x7be4,0x79cf};
                const unsigned symbols[]={measuredFps/100,measuredFps/10%10,measuredFps%10,10,11,12};
                Uint8 red,green,blue,alpha;
                SDL_GetRenderDrawColor(renderer,&red,&green,&blue,&alpha);
                SDL_SetRenderDrawColor(renderer,12,20,32,255);
                SDL_Rect box{12,12,116,36};
                SDL_RenderFillRect(renderer,&box);
                SDL_SetRenderDrawColor(renderer,135,255,186,255);
                SDL_Rect pixels[90]; int count=0;
                for(int i=measuredFps<10?2:measuredFps<100?1:0;i<6;i++)
                    for(int j=0;j<15;j++)if(glyphs[symbols[i]] & (1u<<(14-j)))
                        pixels[count++]={20+(4*i+j%3+(i>=3))*4,20+j/3*4,4,4};
                SDL_RenderFillRects(renderer,pixels,count);
                SDL_SetRenderDrawColor(renderer,red,green,blue,alpha);
            }
        }
        SDL_RenderPresent(renderer);
        next+=period;
        auto now=double(SDL_GetPerformanceCounter());
        if(now<next) SDL_Delay(Uint32((next-now)*1000/SDL_GetPerformanceFrequency()));
        else if(now-next>period*4) next=now;
    }
    Core11::Cast::stop();
    Core11::Stop();
    if(pad) SDL_GameControllerClose(pad);
    if(mic) SDL_CloseAudioDevice(mic);
    if(out) SDL_CloseAudioDevice(out);
    SDL_DestroyTexture(overlay);
    for(auto* screen:screens) SDL_DestroyTexture(screen);
    SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);SDL_Quit();
    wo_finish(error.empty()?nullptr:error.c_str());return error.empty()?0:1;
}
