#include "sctptransport.hpp"

namespace rtc::impl {

void SctpTransport::Init() {}
void SctpTransport::SetSettings(const SctpSettings&) {}
void SctpTransport::Cleanup() {}

SctpTransport::SctpTransport(shared_ptr<Transport> lower, const Configuration&, Ports ports,
                             message_callback, amount_callback, state_callback stateChange)
    : Transport(std::move(lower),std::move(stateChange)), mMaxMessageSize(0),
      mPorts(ports), mSock(nullptr) {
    throw std::logic_error("WoPlay casting supports video only");
}
SctpTransport::~SctpTransport() = default;
void SctpTransport::onBufferedAmount(amount_callback) {}
void SctpTransport::start() {}
void SctpTransport::stop() {}
bool SctpTransport::send(message_ptr) { return false; }
bool SctpTransport::flush() { return false; }
void SctpTransport::closeStream(unsigned int) {}
void SctpTransport::close() {}
unsigned int SctpTransport::maxStream() const { return 0; }
void SctpTransport::clearStats() {}
size_t SctpTransport::bytesSent() { return 0; }
size_t SctpTransport::bytesReceived() { return 0; }
optional<std::chrono::milliseconds> SctpTransport::rtt() { return {}; }
void SctpTransport::incoming(message_ptr) {}
bool SctpTransport::outgoing(message_ptr) { return false; }

}
