#ifndef RIOWINSOCK_H
#define RIOWINSOCK_H

/**
 * MinGW w32api 常缺少 Registered I/O 定义。
 * 结构体成员顺序必须与 MSDN RIO_EXTENSION_FUNCTION_TABLE 一致（cbSize=112, 13 个函数指针）。
 */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0602
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#ifdef RIO_EXTENSION_FUNCTION_TABLE
#undef RIO_EXTENSION_FUNCTION_TABLE
#endif
#ifdef LPRIOCREATECOMPLETIONQUEUE
#undef LPRIOCREATECOMPLETIONQUEUE
#endif
#ifdef LPRIOCREATEREQUESTQUEUE
#undef LPRIOCREATEREQUESTQUEUE
#endif

#ifndef WSAID_MULTIPLE_RIO
#define WSAID_MULTIPLE_RIO                                                       \
    {0x8509e081, 0x96dd, 0x4005, {0xb1, 0x65, 0x9e, 0x2e, 0xe8, 0xc7, 0x9e, 0x3f}}
#endif

#ifndef SIO_GET_MULTIPLE_EXTENSION_FUNCTION_POINTER
#define SIO_GET_MULTIPLE_EXTENSION_FUNCTION_POINTER _WSAIORW(IOC_WS2, 36)
#endif

#ifndef WSA_FLAG_REGISTERED_IO
#define WSA_FLAG_REGISTERED_IO 0x00000100
#endif

#ifndef RIO_MSG_DONT_NOTIFY
#define RIO_MSG_DONT_NOTIFY 0x00000001
#endif
#ifndef RIO_MSG_DEFER
#define RIO_MSG_DEFER 0x00000002
#endif
#ifndef RIO_MSG_COMMIT_ONLY
#define RIO_MSG_COMMIT_ONLY 0x00000004
#endif

#ifndef RIO_EVENT_COMPLETION
#define RIO_EVENT_COMPLETION 1
#endif

typedef struct _RIO_BUFFERID_t *RIO_BUFFERID;
typedef struct _RIO_CQ_t *RIO_CQ;
typedef struct _RIO_RQ_t *RIO_RQ;

#define RIO_INVALID_BUFFERID ((RIO_BUFFERID)0)
#define RIO_INVALID_CQ ((RIO_CQ)0)
#define RIO_INVALID_RQ ((RIO_RQ)0)

typedef struct _RIO_BUF {
    RIO_BUFFERID BufferId;
    ULONG Offset;
    ULONG Length;
} RIO_BUF, *PRIO_BUF;

typedef struct _RIORESULT {
    INT Status;
    DWORD BytesTransferred;
    PVOID SocketContext;
    PVOID RequestContext;
} RIORESULT, *PRIORESULT;

typedef struct RioNotifyComp {
    ULONG Type;
    union {
        struct {
            HANDLE EventHandle;
            BOOL NotifyReset;
        } Event;
    };
} RioNotifyComp;

typedef int(WINAPI *LPRIORECEIVE)(RIO_RQ, PRIO_BUF, ULONG, ULONG, PVOID);
/** MSDN: RQ, pData, Count, pLocal, pRemote, pControl, pFlags, Flags, RequestContext */
typedef BOOL(WINAPI *LPRIORECEIVEEX)(RIO_RQ, PRIO_BUF, ULONG, PRIO_BUF, PRIO_BUF, PRIO_BUF, PRIO_BUF,
                                     ULONG, PVOID);
typedef int(WINAPI *LPRIOSEND)(RIO_RQ, PRIO_BUF, ULONG, ULONG, PVOID);
typedef int(WINAPI *LPRIOSENDEX)(RIO_RQ, PRIO_BUF, ULONG, ULONG, ULONG, PRIO_BUF, PRIO_BUF, PRIO_BUF,
                                 PVOID, PVOID);
typedef void(WINAPI *LPRIOCLOSECOMPLETIONQUEUE)(RIO_CQ);
typedef RIO_CQ(WINAPI *LPRIOCREATECOMPLETIONQUEUE_FN)(DWORD, RioNotifyComp *);
typedef RIO_RQ(WINAPI *LPRIOCREATEREQUESTQUEUE_FN)(SOCKET, ULONG, ULONG, ULONG, ULONG, RIO_CQ, RIO_CQ,
                                                   PVOID);
typedef ULONG(WINAPI *LPRIODEQUEUECOMPLETION)(RIO_CQ, PRIORESULT, ULONG);
typedef void(WINAPI *LPRIODEREGISTERBUFFER)(RIO_BUFFERID);
typedef void(WINAPI *LPRIONOTIFY)(RIO_CQ);
typedef RIO_BUFFERID(WINAPI *LPRIOREGISTERBUFFER)(PCHAR, DWORD);
typedef void(WINAPI *LPRIORESIZECOMPLETIONQUEUE)(RIO_CQ, DWORD);
typedef void(WINAPI *LPRIORESIZEREQUESTQUEUE)(RIO_RQ, DWORD, DWORD);

/** 独立类型名，避免与 MinGW mswsock.h 中旧的 _RIO_EXTENSION_FUNCTION_TABLE 冲突 */
#pragma pack(push, 8)
typedef struct _RIO_TABLE_MSDN {
    DWORD cbSize;
    LPRIORECEIVE RIOReceive;
    LPRIORECEIVEEX RIOReceiveEx;
    LPRIOSEND RIOSend;
    LPRIOSENDEX RIOSendEx;
    LPRIOCLOSECOMPLETIONQUEUE RIOCloseCompletionQueue;
    LPRIOCREATECOMPLETIONQUEUE_FN RIOCreateCompletionQueue;
    LPRIOCREATEREQUESTQUEUE_FN RIOCreateRequestQueue;
    LPRIODEQUEUECOMPLETION RIODequeueCompletion;
    LPRIODEREGISTERBUFFER RIODeregisterBuffer;
    LPRIONOTIFY RIONotify;
    LPRIOREGISTERBUFFER RIORegisterBuffer;
    LPRIORESIZECOMPLETIONQUEUE RIOResizeCompletionQueue;
    LPRIORESIZEREQUESTQUEUE RIOResizeRequestQueue;
} RioApiTable, *PRioApiTable;
#pragma pack(pop)

#endif // RIOWINSOCK_H
