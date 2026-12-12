#include <arpa/inet.h>
#include <cstdio>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>

extern "C" int __real_getnameinfo(const sockaddr*,socklen_t,char*,socklen_t,char*,socklen_t,int);

// ICE only needs numeric addresses. Avoid the Switch DNS IPC for that case.
extern "C" int __wrap_getnameinfo(const sockaddr* address,socklen_t length,char* host,
                                  socklen_t hostSize,char* service,socklen_t serviceSize,int flags) {
    if ((host && !(flags&NI_NUMERICHOST)) || (service && !(flags&NI_NUMERICSERV)))
        return __real_getnameinfo(address,length,host,hostSize,service,serviceSize,flags);
    const void* ip;
    unsigned port;
    if (address && address->sa_family==AF_INET && length>=sizeof(sockaddr_in)) {
        const auto* ipv4=reinterpret_cast<const sockaddr_in*>(address);
        ip=&ipv4->sin_addr;
        port=ntohs(ipv4->sin_port);
    } else if (address && address->sa_family==AF_INET6 && length>=sizeof(sockaddr_in6)) {
        const auto* ipv6=reinterpret_cast<const sockaddr_in6*>(address);
        ip=&ipv6->sin6_addr;
        port=ntohs(ipv6->sin6_port);
    } else {
        return EAI_FAMILY;
    }
    if (host && !inet_ntop(address->sa_family,ip,host,hostSize)) return EAI_OVERFLOW;
    if (service && std::snprintf(service,serviceSize,"%u",port)>=int(serviceSize)) return EAI_OVERFLOW;
    return 0;
}
