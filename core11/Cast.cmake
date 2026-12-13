include(FetchContent)
set(NO_WEBSOCKET ON CACHE BOOL "Disable libdatachannel WebSockets")
set(NO_EXAMPLES ON CACHE BOOL "Disable libdatachannel examples")
set(NO_TESTS ON CACHE BOOL "Disable libdatachannel tests")
FetchContent_Declare(woplay_datachannel
  GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel.git
  GIT_TAG 8c31097ea78f051e857d0aa1b2f6efb26cd12b7e
  GIT_SUBMODULES deps/libjuice deps/libsrtp deps/plog deps/usrsctp
  GIT_SUBMODULES_RECURSE FALSE)
function(woplay_add_datachannel)
  set(BUILD_SHARED_LIBS OFF)
  if(NINTENDO_SWITCH)
    set(USE_MBEDTLS ON)
    set(ENABLE_MBEDTLS OFF)
    set(ENABLE_OPENSSL OFF)
  endif()
  FetchContent_MakeAvailable(woplay_datachannel)
  set(woplay_datachannel_SOURCE_DIR "${woplay_datachannel_SOURCE_DIR}" PARENT_SCOPE)
endfunction()
set(sdk "${GBAS}/../GBAStationEX")
if(NINTENDO_SWITCH)
  set(ENABLE_PROGRAMS OFF CACHE BOOL "Disable Mbed TLS programs")
  set(ENABLE_TESTING OFF CACHE BOOL "Disable Mbed TLS tests")
  add_subdirectory("${sdk}/third_party/mbedtls" "${CMAKE_CURRENT_BINARY_DIR}/cast-mbedtls" EXCLUDE_FROM_ALL)
  target_compile_definitions(mbedcrypto PUBLIC
    MBEDTLS_USER_CONFIG_FILE="woplay_mbedtls_config.h" MBEDTLS_SSL_DTLS_SRTP)
  target_include_directories(mbedcrypto PUBLIC "${sdk}/platform/switch/include/tls")
  target_sources(mbedcrypto PRIVATE "${sdk}/platform/switch/src/tls_entropy.c")
  target_link_libraries(mbedcrypto PUBLIC nx)
  add_library(MbedTLS::MbedTLS INTERFACE IMPORTED GLOBAL)
  target_link_libraries(MbedTLS::MbedTLS INTERFACE mbedtls)
endif()
woplay_add_datachannel()
if(MINGW AND TARGET srtp2)
  # Winsock's ntohl returns unsigned long, unlike the bundled libSRTP's format strings.
  target_compile_options(srtp2 PRIVATE -Wno-error=format -Wno-error=format-extra-args)
endif()
find_path(WOPLAY_X264_INCLUDE x264.h REQUIRED)
find_library(WOPLAY_X264_LIBRARY x264 REQUIRED)
find_path(WOPLAY_OPUS_INCLUDE opus.h PATH_SUFFIXES opus REQUIRED)
find_library(WOPLAY_OPUS_LIBRARY opus REQUIRED)
set(qrcode "${sdk}/third_party/qrcodegen/cpp")
target_sources(woplay_glass PRIVATE CastMenu.cpp "${qrcode}/qrcodegen.cpp")
target_include_directories(woplay_glass PRIVATE "${qrcode}")
target_compile_definitions(woplay_glass PRIVATE WOPLAY_NDS_CAST)
set(cast_target woplay-melonds)
set(http_include "${sdk}/third_party/cpp-httplib")
if(NINTENDO_SWITCH)
  set(cast_target NDS11)
  target_sources(NDS11 PRIVATE CastSwitchThreads.cpp CastSwitchNetwork.cpp)
  target_link_options(NDS11 PRIVATE -Wl,--wrap=pthread_create -Wl,--wrap=getnameinfo)
  target_compile_options(srtp2 PRIVATE -include arpa/inet.h)
  set(compat "${CMAKE_CURRENT_BINARY_DIR}/cast-compat")
  file(MAKE_DIRECTORY "${compat}")
  # libnx has no getifaddrs. The sender binds ICE directly to the active IPv4 address.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${http_include}/httplib.h")
  file(READ "${http_include}/httplib.h" http_header)
  string(REPLACE "#if !defined(_AIX) && !defined(__MVS__)\n#include <ifaddrs.h>"
    "#if !defined(_AIX) && !defined(__MVS__) && !defined(__SWITCH__)\n#include <ifaddrs.h>" http_header "${http_header}")
  string(REPLACE "&& !defined __MVS__\n#define USE_IF2IP"
    "&& !defined __MVS__ && !defined __SWITCH__\n#define USE_IF2IP" http_header "${http_header}")
  string(REPLACE "#include <sys/un.h>"
    "#ifndef __SWITCH__\n#include <sys/un.h>\n#endif" http_header "${http_header}")
  string(REPLACE "#if !defined(_WIN32) || defined(CPPHTTPLIB_HAVE_AFUNIX_H)"
    "#if (!defined(_WIN32) && !defined(__SWITCH__)) || defined(CPPHTTPLIB_HAVE_AFUNIX_H)" http_header "${http_header}")
  string(REPLACE "#elif defined SOCK_CLOEXEC\n      socket_t sock = accept4"
    "#elif defined SOCK_CLOEXEC && !defined(__SWITCH__)\n      socket_t sock = accept4" http_header "${http_header}")
  string(REPLACE "#elif defined _AIX\n  return mktime"
    "#elif defined _AIX || defined(__SWITCH__)\n  return mktime" http_header "${http_header}")
  string(REPLACE "return timegm(&tm_time);" "return mktime(&tm_time);" http_header "${http_header}")
  string(REPLACE "return ::pread(fd_, buf, len, static_cast<off_t>(offset));"
    "static std::mutex read_mutex;\n        const std::lock_guard<std::mutex> lock(read_mutex);\n        if (::lseek(fd_, static_cast<off_t>(offset), SEEK_SET) < 0) return ssize_t(-1);\n        return ::read(fd_, buf, len);" http_header "${http_header}")
  file(CONFIGURE OUTPUT "${compat}/httplib.h" CONTENT "${http_header}" @ONLY)
  set(http_include "${compat}")
  file(WRITE "${compat}/ifaddrs.h" "#pragma once\n")
  # Casting negotiates a video track only. Keep libdatachannel's media transport
  # on libnx without compiling usrsctp's unsupported BSD raw socket backend.
  foreach(target datachannel datachannel-static)
    get_target_property(sources ${target} SOURCES)
    list(FILTER sources EXCLUDE REGEX "(^|/)sctptransport\\.cpp$")
    set_property(TARGET ${target} PROPERTY SOURCES "${sources}")
    foreach(property LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
      get_target_property(links ${target} ${property})
      list(FILTER links EXCLUDE REGEX "Usrsctp::Usrsctp")
      set_property(TARGET ${target} PROPERTY ${property} "${links}")
    endforeach()
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/CastSwitchSctp.cpp")
    target_include_directories(${target} PRIVATE
      "${compat}"
      "${woplay_datachannel_SOURCE_DIR}/src/impl"
      "${woplay_datachannel_SOURCE_DIR}/deps/usrsctp/usrsctplib")
  endforeach()
  # libnx has no pipe. Reuse libjuice's UDP loopback wake-up in its polling thread.
  set(juice_source "${woplay_datachannel_SOURCE_DIR}/deps/libjuice/src")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${juice_source}/conn_poll.c")
  file(READ "${juice_source}/conn_poll.c" juice_poll)
  string(REPLACE "#ifdef _WIN32" "#if defined(_WIN32) || defined(__SWITCH__)" juice_poll "${juice_poll}")
  string(REPLACE "#ifndef _WIN32\n\tclose(registry_impl->interrupt_pipe_out);"
    "#if defined(__SWITCH__)\n\tclosesocket(registry_impl->interrupt_sock);\n#elif !defined(_WIN32)\n\tclose(registry_impl->interrupt_pipe_out);" juice_poll "${juice_poll}")
  string(REPLACE "WSAENOTSOCK" "ENOTSOCK" juice_poll "${juice_poll}")
  string(REPLACE "interrupt_config.bind_address = \"localhost\"" "interrupt_config.bind_address = \"127.0.0.1\""
    juice_poll "${juice_poll}")
  string(REPLACE "udp_sendto_self(registry_impl->interrupt_sock, &dummy, 0)"
    "udp_sendto_self(registry_impl->interrupt_sock, &dummy, 1)" juice_poll "${juice_poll}")
  string(REPLACE "int left = 1000;" "int left = 1;" juice_poll "${juice_poll}")
  string(REPLACE "if (ret == -SEAGAIN || ret == -SEWOULDBLOCK)"
    "if (ret >= 0 || ret == -SEAGAIN || ret == -SEWOULDBLOCK)" juice_poll "${juice_poll}")
  string(REPLACE "while (udp_recvfrom(interrupt_pfd->fd, &dummy, 1, &src) >= 0) {\n\t\t\t// Ignore\n\t\t}"
    "(void)udp_recvfrom(interrupt_pfd->fd, &dummy, 1, &src);" juice_poll "${juice_poll}")
  string(REPLACE "int ret = poll(pfds.pfds, pfds.size, (int)timediff);"
    "int ret = poll(pfds.pfds, pfds.size, timediff > 20 ? 20 : (int)timediff);" juice_poll "${juice_poll}")
  file(CONFIGURE OUTPUT "${compat}/conn_poll.c" CONTENT "${juice_poll}" @ONLY)
  foreach(target juice juice-static)
    get_target_property(sources ${target} SOURCES)
    list(FILTER sources EXCLUDE REGEX "(^|/)conn_poll\\.c$")
    set_property(TARGET ${target} PROPERTY SOURCES "${sources}")
    target_sources(${target} PRIVATE "${compat}/conn_poll.c")
    target_include_directories(${target} PRIVATE "${compat}" "${juice_source}")
    target_compile_definitions(${target} PRIVATE NO_IFADDRS __BYTE_ORDER=__BYTE_ORDER__)
  endforeach()
  target_compile_definitions(NDS11 PRIVATE WOPLAY_NDS_CAST)
else()
  set_source_files_properties(Cast.cpp PROPERTIES COMPILE_DEFINITIONS "_WIN32_WINNT=0x0A00")
  target_link_libraries(woplay-melonds PRIVATE iphlpapi)
endif()
if(WIN32)
  set(GEN_FILES ON)
  set(ENABLE_PROGRAMS OFF CACHE BOOL "Disable Mbed TLS programs")
  set(ENABLE_TESTING OFF CACHE BOOL "Disable Mbed TLS tests")
  add_subdirectory("${sdk}/third_party/mbedtls" "${CMAKE_CURRENT_BINARY_DIR}/cast-mbedtls" EXCLUDE_FROM_ALL)
endif()
target_link_libraries(${cast_target} PRIVATE mbedtls)
# Match the TLS library ABI even when devkitPro also provides mbedTLS 2.x.
target_include_directories(${cast_target} BEFORE PRIVATE "${sdk}/third_party/mbedtls/include")
target_sources(${cast_target} PRIVATE Cast.cpp MicIdentity.cpp)
target_include_directories(${cast_target} PRIVATE "${WOPLAY_X264_INCLUDE}" "${WOPLAY_OPUS_INCLUDE}" "${http_include}"
  "${sdk}/tools/cores/native")
target_link_libraries(${cast_target} PRIVATE datachannel-static "${WOPLAY_X264_LIBRARY}" "${WOPLAY_OPUS_LIBRARY}")
