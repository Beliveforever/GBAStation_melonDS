#include <enet/enet.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>

// libnx implements sendmsg/recvmsg through the batched BSD commands. Use the
// single-datagram BSD interface for ENet on both Horizon and Switch emulators.
extern "C" int __wrap_enet_socket_send(ENetSocket fd,const ENetAddress* dest,const ENetBuffer* buffers,size_t count) {
    std::array<unsigned char,ENET_PROTOCOL_MAXIMUM_MTU> packet;
    size_t size=0;
    for(size_t i=0;i<count;++i) {
        if(buffers[i].dataLength>packet.size()-size)return -1;
        std::memcpy(packet.data()+size,buffers[i].data,buffers[i].dataLength);
        size+=buffers[i].dataLength;
    }
    sockaddr_in addr{};addr.sin_family=AF_INET;
    if(dest){addr.sin_addr.s_addr=dest->host;addr.sin_port=htons(dest->port);}
    auto sent=sendto(fd,packet.data(),size,0,dest?reinterpret_cast<sockaddr*>(&addr):nullptr,dest?sizeof(addr):0);
    return sent<0 && (errno==EAGAIN || errno==EWOULDBLOCK)?0:int(sent);
}
extern "C" int __wrap_enet_socket_receive(ENetSocket fd,ENetAddress* source,ENetBuffer* buffers,size_t count) {
    std::array<unsigned char,ENET_PROTOCOL_MAXIMUM_MTU+1> packet;
    sockaddr_in addr{};socklen_t addrlen=sizeof(addr);
    auto received=recvfrom(fd,packet.data(),packet.size(),0,reinterpret_cast<sockaddr*>(&addr),&addrlen);
    if(received<0)return errno==EAGAIN || errno==EWOULDBLOCK ? 0 : -1;
    if(size_t(received)==packet.size())return 0;
    if(source){source->host=addr.sin_addr.s_addr;source->port=ntohs(addr.sin_port);}
    size_t offset=0;
    for(size_t i=0;i<count && offset<size_t(received);++i){
        auto size=std::min(buffers[i].dataLength,size_t(received)-offset);
        std::memcpy(buffers[i].data,packet.data()+offset,size);
        offset+=size;
    }
    return offset==size_t(received)?int(received):-1;
}
