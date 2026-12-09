// The donor frontend supplies the filesystem and threads. WoPlay supplies the DS radio transport.
#define Mic_ReadInput UnusedFrontendMicRead
#define MP_Begin UnusedFrontendMP_Begin
#define MP_End UnusedFrontendMP_End
#define MP_SendPacket UnusedFrontendMP_SendPacket
#define MP_RecvPacket UnusedFrontendMP_RecvPacket
#define MP_SendCmd UnusedFrontendMP_SendCmd
#define MP_SendReply UnusedFrontendMP_SendReply
#define MP_SendAck UnusedFrontendMP_SendAck
#define MP_RecvHostPacket UnusedFrontendMP_RecvHostPacket
#define MP_RecvReplies UnusedFrontendMP_RecvReplies
#include "platform.cpp"
