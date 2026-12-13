#include "Cast.h"
#ifdef WOPLAY_CAST_3DS
void JoinCastWorkers();
#endif
#include "CastPages.h"
#include "RemoteMicPage.h"
#include "MicIdentity.h"
#include "native_game.h"
#ifdef __SWITCH__
#include "CastSwitchThreads.h"
#include <switch.h>
#include <arpa/inet.h>
#else
#include <winsock2.h>
#include <iphlpapi.h>
#endif
#define CPPHTTPLIB_MBEDTLS_SUPPORT
#include <httplib.h>
#include <rtc/rtc.hpp>
#include <opus.h>
#include <x264.h>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#ifndef __SWITCH__
#include <random>
#endif
#include <thread>

namespace Core11::Cast {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
constexpr int width=screenWidth,height=screenHeight;
constexpr std::size_t screenPixels=width*height;
using Pixels=std::array<std::uint32_t,screenPixels*2>;
enum class Mode { Browser, Microphone };

std::string randomToken() {
    std::array<unsigned char,16> secret{};
#ifdef __SWITCH__
        randomGet(secret.data(), secret.size());
#else
        std::random_device random;
        for (auto& byte : secret) byte = static_cast<unsigned char>(random());
#endif
        std::string path;
        constexpr char digits[] = "0123456789abcdef";
        for (auto byte : secret) {
            path += digits[byte >> 4];
            path += digits[byte & 15];
        }
    return path;
}

std::string lanAddress() {
#ifdef __SWITCH__
    const auto address = static_cast<in_addr_t>(gethostid());
    char text[INET_ADDRSTRLEN]{};
    return address && address != INADDR_NONE && inet_ntop(AF_INET, &address, text, sizeof(text)) ? text : "";
#else
    ULONG size = 0;
    GetAdaptersInfo(nullptr, &size);
    if (!size) return "127.0.0.1";
    std::vector<unsigned char> storage(size);
    auto* adapters = reinterpret_cast<IP_ADAPTER_INFO*>(storage.data());
    if (GetAdaptersInfo(adapters, &size) != ERROR_SUCCESS) return "127.0.0.1";
    for (auto* adapter = adapters; adapter; adapter = adapter->Next) {
        const std::string address = adapter->IpAddressList.IpAddress.String;
        const std::string gateway = adapter->GatewayList.IpAddress.String;
        if (gateway != "0.0.0.0" && address != "0.0.0.0" && address.rfind("169.254.", 0) != 0)
            return address;
    }
    return "127.0.0.1";
#endif
}

struct Encoder {
    x264_t* handle = nullptr;
    x264_picture_t picture{};
    bool allocated = false;
    int64_t index = 0;

    bool open() {
        x264_param_t config{};
        if (x264_param_default_preset(&config, "ultrafast", "zerolatency") < 0) return false;
        config.i_width=width;
        config.i_height=2*height;
        config.i_csp = X264_CSP_I420;
        config.i_fps_num = 30;
        config.i_fps_den = 1;
        config.i_threads = 1;
        config.i_keyint_max = 30;
        config.i_level_idc = 31;
        config.b_repeat_headers = 1;
        config.b_annexb = 1;
        config.i_log_level = X264_LOG_NONE;
        if (x264_param_apply_profile(&config, "baseline") < 0) return false;
        handle = x264_encoder_open(&config);
        allocated = x264_picture_alloc(&picture, X264_CSP_I420, config.i_width, config.i_height) == 0;
        return handle && allocated;
    }
    ~Encoder() {
        if (allocated) x264_picture_clean(&picture);
        if (handle) x264_encoder_close(handle);
    }
    void convertNative(const Pixels& pixels) {
        auto& image = picture.img;
        for (int y = 0; y < 2*height; y += 2) {
            for (int x = 0; x < width; x += 2) {
                int red = 0, green = 0, blue = 0;
                for (int dy = 0; dy < 2; ++dy) {
                    auto* luma = image.plane[0] + (y + dy) * image.i_stride[0] + x;
                    for (int dx = 0; dx < 2; ++dx) {
                        const auto rgb = pixels[(y + dy) * width + x + dx];
                        const int r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
                        luma[dx] = ((66*r + 129*g + 25*b + 128) >> 8) + 16;
                        red += r; green += g; blue += b;
                    }
                }
                image.plane[1][y/2 * image.i_stride[1] + x/2] = (112*blue - 38*red - 74*green + 131584) >> 10;
                image.plane[2][y/2 * image.i_stride[2] + x/2] = (112*red - 94*green - 18*blue + 131584) >> 10;
            }
        }
    }
    struct Frame { const std::uint8_t* data; int size; bool keyframe; };
    Frame encode(const Pixels& pixels, bool keyframe) {
        convertNative(pixels);
        picture.i_type = keyframe ? X264_TYPE_IDR : X264_TYPE_AUTO;
        picture.i_pts = index++;
        x264_nal_t* nals = nullptr;
        int count = 0;
        x264_picture_t output{};
        const int size = x264_encoder_encode(handle, &nals, &count, &picture, &output);
        return {size>0?nals[0].p_payload:nullptr,size,output.b_keyframe!=0};
    }
};

class MicInput {
public:
    MicInput() {
        int error=OPUS_OK;
        decoder=opus_decoder_create(48000,1,&error);
        if (error!=OPUS_OK) throw std::runtime_error("Opus decoder initialization failed");
    }
    ~MicInput() { opus_decoder_destroy(decoder); }
    void receive(const rtc::binary& payload) {
        std::lock_guard lock(mutex);
        const int frames=opus_decode(decoder,reinterpret_cast<const unsigned char*>(payload.data()),
                                     static_cast<opus_int32>(payload.size()),buffer.data(),buffer.size(),0);
        for (int i=0;i<frames;++i) {
            // Convert 48 kHz Opus to the 44.1 kHz input used by the core.
            phase+=147;
            if (phase<160) continue;
            phase-=160;
            if (pending.size()==2646) pending.pop_front();
            pending.push_back(buffer[i]);
        }
    }
    void read(std::int16_t* samples,std::size_t count) {
        std::fill_n(samples,count,0);
        std::unique_lock lock(mutex,std::try_to_lock);
        if (!lock) return;
        const auto take=std::min(count,pending.size());
        std::copy_n(pending.begin(),take,samples);
        pending.erase(pending.begin(),pending.begin()+take);
    }
private:
    OpusDecoder* decoder=nullptr;
    std::array<opus_int16,5760> buffer{};
    std::mutex mutex;
    std::deque<std::int16_t> pending;
    int phase=0;
};

struct Viewer {
    std::string id;
    std::shared_ptr<rtc::PeerConnection> peer;
    std::shared_ptr<rtc::Track> track;
    std::shared_ptr<MicInput> mic;
    Clock::time_point created = Clock::now();
};

#ifdef __SWITCH__
std::string lanAnswer(const std::string& sdp,const std::string& receiver) {
    std::istringstream input(sdp);
    std::string line,result;
    while (std::getline(input,line)) {
        if (!line.empty() && line.back()=='\r') line.pop_back();
        if (line.rfind("a=candidate:",0)==0) {
            std::istringstream fields(line);
            std::string foundation,component,transport,priority,address;
            if (!(fields>>foundation>>component>>transport>>priority>>address) || address!=receiver) continue;
        }
        result+=line+"\r\n";
    }
    return result;
}
#endif

class Session {
public:
    explicit Session(Mode mode):mode(mode) {}
    std::string url, setupUrl, fingerprint;
    const Mode mode;
    ~Session() { shutdown(); }
    bool launch() {
#ifdef __SWITCH__
#ifndef WOPLAY_CAST_3DS
        if (R_FAILED(socketInitializeDefault())) return false;
#endif
        // RF already owns the socket service for its multiplayer lobby.
        sockets = true;
#endif
        address = lanAddress();
        if (address.empty()) {
            woplay_core_log(3,"cast","No local IPv4 address");
            return false;
        }
        const auto path = "/" + randomToken();
#ifdef __SWITCH__
        SwitchThreadScope castingThreads;
#ifdef WOPLAY_CAST_3DS
        rtc::InitLogger(rtc::LogLevel::Warning, [](rtc::LogLevel, std::string message) {
            woplay_core_log(3,"WebRTC",message.c_str());
        });
#endif
#endif
        if (mode!=Mode::Microphone && !encoder.open()) {
            woplay_core_log(3,"cast","Cannot start H.264 encoder");
            return false;
        }
        mountBrowser(server,path);
        constexpr int microphonePort=17643;
        const int port = mode==Mode::Microphone && server.bind_to_port("0.0.0.0",microphonePort)
            ? microphonePort : server.bind_to_any_port("0.0.0.0");
        if (port <= 0) {
            woplay_core_log(3,"cast","Cannot bind HTTP listener");
            return false;
        }
        url = "http://" + address + ":" + std::to_string(port) + path;
        if (mode==Mode::Microphone) {
            try {
                enableSecureMic(path);
            } catch (const std::exception& e) {
                woplay_core_log(3,"cast",e.what());
                if (secure) secure->stop();
                if (https.joinable()) https.join();
                secure.reset();
                fingerprint.clear();
            }
        }
        http = std::thread([this] { server.listen_after_bind(); });
        if (mode==Mode::Browser) worker=std::thread([this]{encode();});
        return true;
    }

    std::shared_ptr<Viewer> client() {
        std::lock_guard lock(mutex);
        return viewerPeer;
    }
    void submit(const std::uint32_t* top,const std::uint32_t* bottom) {
        const auto now = Clock::now();
        if (mode==Mode::Microphone || !top || now<nextFrame || !bottom) return;
        std::unique_lock lock(mutex, std::try_to_lock);
        if (!lock || !viewerPeer || !viewerPeer->track->isOpen()) return;
        constexpr auto interval = std::chrono::microseconds(33333);
        // A late emulation tick should not push all subsequent captures back.
        // Reset the schedule after pauses, rather than generating catch-up frames.
        nextFrame = now-nextFrame>2*interval ? now+interval : nextFrame+interval;
        std::copy_n(top,screenPixels,latest.data());
        std::copy_n(bottom,screenPixels,latest.data()+screenPixels);
        timestamp = now;
        pending = true;
        ready.notify_one();
    }
private:
    void enableSecureMic(const std::string& setupPath) {
        MicIdentity identity;
        identity.load(std::filesystem::u8path(wo_system_dir()).parent_path()/"common"/"remote-mic",address);
        secure=std::make_unique<httplib::SSLServer>(httplib::SSLServer::PemMemory{
            identity.leafPem.c_str(),identity.leafPem.size(),identity.keyPem.c_str(),
            identity.keyPem.size(),nullptr,0,nullptr});
        if (!secure->is_valid()) throw std::runtime_error("Cannot initialize microphone TLS");
        // Keep the HTTPS session token off the untrusted bootstrap connection.
        const auto path="/"+randomToken();
        mountBrowser(*secure,path);
        const int port=secure->bind_to_port("0.0.0.0",17644) ? 17644 : secure->bind_to_any_port("0.0.0.0");
        if (port<=0) throw std::runtime_error("Cannot bind microphone TLS listener");
        const auto live="https://"+address+":"+std::to_string(port)+path;
        server.Get(setupPath+"/WoPlay-Mic.crt",[root=std::move(identity.publicRoot)](const auto&,auto& res){
            res.set_header("Content-Disposition","attachment; filename=\"WoPlay-Mic.crt\"");
            res.set_content(root,"application/x-x509-ca-cert");
        });
        https=std::thread([this]{secure->listen_after_bind();});
        secure->wait_until_ready();
        if (!secure->is_running()) throw std::runtime_error("Cannot start microphone TLS listener");
        setupUrl=url;
        fingerprint=std::move(identity.fingerprint);
        url=live;
    }
    void mountBrowser(httplib::Server& endpoint,const std::string& path) {
        endpoint.new_task_queue = [] { return new httplib::ThreadPool(2, 2, 4); };
        endpoint.set_payload_max_length(16384).set_read_timeout(3, 0).set_write_timeout(3, 0);
        endpoint.set_error_logger([](const httplib::Error& failure, const httplib::Request* request) {
            if (request && request->path.size()>=7 && request->path.compare(request->path.size()-7,7,"/answer")==0)
                woplay_core_log(3,"cast",httplib::to_string(failure).c_str());
        });
        endpoint.set_default_headers({{"Cache-Control","no-store"}, {"Referrer-Policy","no-referrer"},
                                      {"X-Content-Type-Options","nosniff"}, {"X-Frame-Options","DENY"}});
        endpoint.Get(path,[this,plain=&endpoint==&server](const auto&,auto& response){
            if (mode==Mode::Microphone)
                response.set_content(microphonePage(plain ? fingerprint : std::string{}),"text/html; charset=utf-8");
            else
                response.set_content(remotePage(),"text/html; charset=utf-8");
        });
        endpoint.Post(path + "/offer", [this](const auto& request, auto& response) {
            const auto id = request.get_header_value("X-WoPlay-Viewer");
            if (id.size() != 24 || id.find_first_not_of("0123456789abcdef") != std::string::npos) {
                response.status = 400;
                return;
            }
            offer(id,response);
        });
        endpoint.Post(path + "/answer", [this](const auto& request, auto& response) {
            const auto packed=request.get_header_value("X-WoPlay-SDP");
            const auto answer=packed.empty()?request.body:httplib::decode_query_component(packed);
            response.status=acceptAnswer(request.get_header_value("X-WoPlay-Viewer"),answer,request.remote_addr);
        });
        endpoint.Post(path + "/leave", [this](const auto& request, auto& response) {
            if (auto current = client(); current && current->id == request.get_header_value("X-WoPlay-Viewer"))
                current->peer->close();
            response.status = 204;
        });
    }
    int acceptAnswer(const std::string& id,std::string answer,const std::string& remoteAddress) {
#ifndef __SWITCH__
        (void)remoteAddress;
#endif
        const auto current=client();
        if (!current || current->id!=id ||
            current->peer->signalingState()!=rtc::PeerConnection::SignalingState::HaveLocalOffer)
            return 409;
        try {
#ifdef __SWITCH__
            // Browser mDNS addresses are learned through ICE checks.
            answer=lanAnswer(answer,remoteAddress);
#endif
            current->peer->setRemoteDescription(rtc::Description(answer,rtc::Description::Type::Answer));
            return 204;
        } catch (const std::exception& failure) {
            woplay_core_log(3,"cast",failure.what());
            return 400;
        }
    }

    void offer(const std::string& id, httplib::Response& response) {
        try {
            woplay_core_log(2,"cast","WebRTC offer requested");
            auto current = std::make_shared<Viewer>();
            current->id = id;
            rtc::Configuration config;
            config.disableAutoNegotiation = true;
#ifdef __SWITCH__
            config.bindAddress = address;
#endif
            current->peer = std::make_shared<rtc::PeerConnection>(config);
            woplay_core_log(2,"cast","WebRTC peer created");
            current->peer->onStateChange([](auto state) {
                using State=rtc::PeerConnection::State;
                if (state==State::Connected) woplay_core_log(2,"cast","WebRTC connection established");
                if (state==State::Failed) woplay_core_log(3,"cast","WebRTC connection failed");
            });
            if (mode==Mode::Microphone) {
                rtc::Description::Audio media("mic",rtc::Description::Direction::RecvOnly);
                media.addOpusCodec(111);
                current->mic=std::make_shared<MicInput>();
                current->track=current->peer->addTrack(media);
                auto depacketizer=std::make_shared<rtc::OpusRtpDepacketizer>();
                // Incoming handlers run from the end of the chain.
                depacketizer->addToChain(std::make_shared<rtc::RtcpReceivingSession>());
                current->track->setMediaHandler(depacketizer);
                current->track->onFrame([mic=current->mic](rtc::binary packet,rtc::FrameInfo){
                    mic->receive(packet);
                });
            } else {
                constexpr int payload=102;
                constexpr std::uint32_t ssrc=584372;
                rtc::Description::Video media("screens",rtc::Description::Direction::SendOnly);
                media.addH264Codec(payload);
                media.addSSRC(ssrc,"woplay-nds","woplay","screens");
                current->track=current->peer->addTrack(media);
                auto rtp=std::make_shared<rtc::RtpPacketizationConfig>(ssrc,"woplay-nds",payload,90000);
                auto packetizer=std::make_shared<rtc::H264RtpPacketizer>(rtc::NalUnit::Separator::StartSequence,rtp);
                packetizer->addToChain(std::make_shared<rtc::RtcpSrReporter>(rtp));
                packetizer->addToChain(std::make_shared<rtc::RtcpNackResponder>());
                current->track->setMediaHandler(packetizer);
            }
            std::shared_ptr<Viewer> previous;
            {
                std::lock_guard lock(mutex);
                if (viewerPeer) {
                    using State = rtc::PeerConnection::State;
                    const auto state = viewerPeer->peer->state();
                    if (state == State::Connected || ((state == State::New || state == State::Connecting) &&
                        Clock::now() - viewerPeer->created < 12s)) {
                        response.status = 409;
                        return;
                    }
                }
                previous = std::exchange(viewerPeer, current);
                pending = false;
            }
            if (previous) previous->peer->close();
            current->peer->setLocalDescription(rtc::Description::Type::Offer);
            const auto deadline = Clock::now() + 2s;
            while (current->peer->gatheringState() != rtc::PeerConnection::GatheringState::Complete
                   && Clock::now() < deadline) std::this_thread::sleep_for(5ms);
            const auto description = current->peer->localDescription();
            if (!description) throw std::runtime_error("No local description");
            response.set_content(std::string(*description), "application/sdp");
            woplay_core_log(2,"cast","WebRTC offer ready");
        } catch (const std::exception& failure) {
            woplay_core_log(3,"cast",failure.what());
            response.status = 503;
        }
    }
    void encode() {
        auto pixels = std::make_unique<Pixels>();
        std::weak_ptr<Viewer> previous;
        const auto epoch = Clock::now();
        unsigned samples = 0;
        double encodeMs = 0, queueMs = 0;
        std::unique_lock lock(mutex);
        for (;;) {
            ready.wait(lock, [this] { return pending || stopping; });
            if (stopping) break;
            *pixels = latest;
            const auto time = timestamp;
            const auto current = viewerPeer;
            pending = false;
            lock.unlock();
            if (current && current->track->isOpen()) {
                try {
                    const auto begin = Clock::now();
                    const auto frame=encoder.encode(*pixels,current!=previous.lock());
                    if (frame.size>0) {
                        current->track->sendFrame(reinterpret_cast<const rtc::byte*>(frame.data),frame.size,
                                                  rtc::FrameInfo(std::chrono::duration<double>(time-epoch)));
                    }
                    previous = current;
                    using Milliseconds = std::chrono::duration<double,std::milli>;
                    queueMs += Milliseconds(begin-time).count();
                    encodeMs += Milliseconds(Clock::now()-begin).count();
                    if (++samples == 120) {
                        const auto report = "120 frames, queue avg " + std::to_string(queueMs/samples) +
                                            " ms, encode/send avg " + std::to_string(encodeMs/samples) + " ms";
                        woplay_core_log(2,"cast",report.c_str());
                        samples = 0;
                        encodeMs = queueMs = 0;
                    }
                } catch (const std::exception&) {
                    if (current) current->peer->close();
                }
            }
            lock.lock();
        }
    }
    void shutdown() {
        server.stop();
        if (secure) secure->stop();
        if (http.joinable()) http.join();
        if (https.joinable()) https.join();
        secure.reset();
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }
        ready.notify_one();
        if (worker.joinable()) worker.join();
        if (viewerPeer) {
            viewerPeer->peer->close();
            viewerPeer.reset();
        }
#ifdef __SWITCH__
        if (sockets) {
            SwitchThreadScope cleanupThreads;
            rtc::Cleanup().wait();
#ifdef WOPLAY_CAST_3DS
            JoinCastWorkers();
#else
            socketExit();
#endif
        }
#endif
    }
    Encoder encoder;
    httplib::Server server;
    std::unique_ptr<httplib::SSLServer> secure;
    std::thread http, https, worker;
    std::mutex mutex;
    std::condition_variable ready;
    std::shared_ptr<Viewer> viewerPeer;
    std::string address;
    Pixels latest{};
    Clock::time_point timestamp{}, nextFrame{};
    bool pending = false, stopping = false;
#ifdef __SWITCH__
    bool sockets = false;
#endif
};

#ifdef WOPLAY_CAST_3DS
// RF has independent GPU and emulation threads. Never wait on session teardown.
std::mutex sessionMutex;
#endif
std::unique_ptr<Session> active;
std::string error;
Mode requestedMode=Mode::Browser;
}

static void startSession(Mode mode) {
#ifdef WOPLAY_CAST_3DS
    std::lock_guard lock(sessionMutex);
#endif
    if (active && active->mode==mode) return;
    requestedMode=mode;
    active.reset();
    error.clear();
    try {
        auto session=std::make_unique<Session>(mode);
        if (session->launch()) {
            active = std::move(session);
            return;
        }
    } catch (const std::exception& failure) {
        woplay_core_log(3,"cast",failure.what());
    }
    error = "无法开启远程功能，请检查本机网络后重试。";
}
void start() { startSession(Mode::Browser); }
void startMicrophone() { startSession(Mode::Microphone); }
void stop() {
#ifdef WOPLAY_CAST_3DS
    std::lock_guard lock(sessionMutex);
#endif
    active.reset();
    error.clear();
}
#ifdef WOPLAY_CAST_3DS
bool wantsFrame() {
    std::unique_lock lock(sessionMutex,std::try_to_lock);
    return lock && active && active->mode==Mode::Browser && status().connected;
}
#endif
static Status modeStatus(Mode mode) {
    if (!active) return {{},requestedMode==mode?error:std::string{},false};
    if (active->mode!=mode) return {};
    auto current = active->client();
    return {active->url,{},current && current->track && current->track->isOpen(),
            active->setupUrl,active->fingerprint};
}
Status status() { return modeStatus(Mode::Browser); }
Status microphoneStatus() { return modeStatus(Mode::Microphone); }
bool readMicrophone(std::int16_t* samples,std::size_t count) {
#ifdef WOPLAY_CAST_3DS
    std::unique_lock lock(sessionMutex,std::try_to_lock);
    if (!lock) return false;
#endif
    if (!active || active->mode!=Mode::Microphone) return false;
    auto current=active->client();
    if (current && current->track->isOpen()) current->mic->read(samples,count);
    else std::fill_n(samples,count,0);
    return true;
}
void frame(const std::uint32_t* top,const std::uint32_t* bottom) {
#ifdef WOPLAY_CAST_3DS
    std::unique_lock lock(sessionMutex,std::try_to_lock);
    if (!lock) return;
#endif
    if (active) active->submit(top,bottom);
}
}
