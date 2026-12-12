#pragma once

namespace Core11::Cast {
// libnx's default pthread stack is small for HTTP signaling and DTLS.
// Apply the larger default only to the casting thread tree.
class SwitchThreadScope {
public:
    SwitchThreadScope();
    ~SwitchThreadScope();
    SwitchThreadScope(const SwitchThreadScope&) = delete;
    SwitchThreadScope& operator=(const SwitchThreadScope&) = delete;
private:
    bool previous;
};
}
