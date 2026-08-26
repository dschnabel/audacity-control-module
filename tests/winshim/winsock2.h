// TEST-ONLY shim: lets the Windows-only TcpServer.cpp compile and run on Linux
// so its threading, line-splitting and shutdown logic can be exercised.
// Not part of the shipped module.
#pragma once
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cerrno>

using SOCKET = int;
using BOOL = int;
using DWORD = unsigned long;
#ifndef TRUE
#define TRUE 1
#endif
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR   (-1)
#define SD_BOTH        SHUT_RDWR
#ifndef SO_EXCLUSIVEADDRUSE
#define SO_EXCLUSIVEADDRUSE SO_REUSEADDR
#endif
#define MAKEWORD(a, b) ((short)(((unsigned char)(a)) | ((unsigned char)(b)) << 8))

struct WSADATA { int unused; };
inline int WSAStartup(short, WSADATA *) { return 0; }
inline int WSACleanup() { return 0; }
inline int WSAGetLastError() { return errno; }
inline int closesocket(SOCKET s) { return ::close(s); }

// Windows ignores select()'s first argument; POSIX does not. The production
// code passes 0, so route it through a wrapper that derives nfds itself.
inline int shim_select(fd_set *r, fd_set *w, fd_set *e, timeval *t)
{
   return ::select(FD_SETSIZE, r, w, e, t);
}
#define select(nfds, r, w, e, t) shim_select(r, w, e, t)
