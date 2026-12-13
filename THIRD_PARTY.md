# 投屏组件的第三方许可

- libdatachannel 0.24.0，MPL 2.0。源码与许可证见 <https://github.com/paullouisageneau/libdatachannel/tree/8c31097ea78f051e857d0aa1b2f6efb26cd12b7e>。
- libjuice、libSRTP、plog 和 usrsctp 使用 libdatachannel 在上述提交固定的子模块版本。各子模块源码包含对应的许可证。Switch 投屏仅使用媒体传输，构建时不链接 usrsctp。
- x264，GPL 2.0 或更新版本。Windows 测试包使用 MinGW x264 运行库。Switch 实验构建使用提交 `b35605ace3ddf7c1a5d67a2eb553f034aef41d55`。源码和许可证见 <https://code.videolan.org/videolan/x264>。
- cpp-httplib 和 Nayuki QR Code generator（均为 MIT），以及 Switch、Windows 使用的 Mbed TLS（Apache 2.0 或 GPL 2.0 或更新版本），来自 WoPlay 前端锁定的第三方依赖目录，源码中附带对应许可证。
- Opus，BSD 3-Clause，用于解码远程麦克风。源码与许可证见 <https://github.com/xiph/opus>。
