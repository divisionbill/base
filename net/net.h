#ifndef NET_H
#define NET_H

// Network layer: UDP sockets, TCP connections, and waiting on many of them
// at once. One backend per OS: net/linux/net.cpp, net/win32/net.cpp
// (link ws2_32 on Windows). Everything else a program asks of the system is
// the os layer.
//
// UDP sockets are handles from net_udp_open, as many as a program wants
// (a server and its test clients can live in one process). TCP connections
// and listeners are the system's own handles. Everything is non-blocking:
// nothing here waits except net_wait and net_tcp_send.

#include "base/core.h"

#define NET_PACKET_MAX 1500 // the largest UDP payload sent or received
#define NET_UDP_MAX    64   // UDP sockets open at once

enum NetFamily : u8
{
    NET_FAMILY_NONE = 0,
    NET_FAMILY_IPV4 = 4,
    NET_FAMILY_IPV6 = 6, // not resolved or sent yet
};

// An address and port, the same 20 bytes on every platform, so it can go
// into a protocol as it is.
struct NetAddress
{
    NetFamily family;
    u8        reserved;
    u16       port;
    u8        ip[16]; // IPv4 uses the first 4 bytes
};

static_assert(sizeof(NetAddress) == 20, "NetAddress layout");

// ---- addresses --------------------------------------------------------------

b32 net_resolve(const char *host_and_port, NetAddress *out); // "host:port", IPv4 for now

// "a.b.c.d:port".
inline void net_format_address(const NetAddress *a, char *out, u32 size)
{
    snprintf(out, size, "%u.%u.%u.%u:%u", a->ip[0], a->ip[1], a->ip[2], a->ip[3], a->port);
}

inline b32 net_address_equal(const NetAddress *a, const NetAddress *b)
{
    b32 result = a->family == b->family && a->port == b->port && memcmp(a->ip, b->ip, sizeof(a->ip)) == 0;

    return result;
}

// The address this machine uses on the way toward `toward` (its LAN address
// behind a router), port 0. Sends nothing. False when there is no route.
b32 net_local_address(const NetAddress *toward, NetAddress *out);

// ---- UDP --------------------------------------------------------------------

s32  net_udp_open(u16 port); // -1 on failure; port 0: any free port
u16  net_udp_port(s32 socket); // the port it is bound to
void net_udp_close(s32 socket);
void net_udp_send(s32 socket, const NetAddress *to, const void *data, u32 size);
u32  net_udp_receive(s32 socket, NetAddress *from, void *buffer, u32 capacity); // bytes, 0 = nothing waiting

// Testing on one machine: what this socket receives is delayed by lag_ms
// plus up to jitter_ms more (so packets can arrive out of order), and
// loss_percent of it is dropped. All 0 turns it off. Delayed packets wait in
// the library, not the socket: net_wait does not wake for them.
void net_udp_simulate(s32 socket, u32 lag_ms, u32 jitter_ms, u32 loss_percent);

// ---- TCP --------------------------------------------------------------------

s32  net_tcp_connect(const NetAddress *to);                         // -1 on failure
s32  net_tcp_connect_start(const NetAddress *to);                   // without waiting: -1 on failure, else a connection
s32  net_tcp_connect_check(s32 connection);                         // 1 connected, 0 not yet, -1 failed
s32  net_tcp_listen(u16 port);                                      // -1 on failure
s32  net_tcp_accept(s32 listener);                                  // -1 when nobody is waiting
b32  net_tcp_send(s32 connection, const void *data, u32 size);      // all of it, waiting if needed; false on error
s32  net_tcp_send_some(s32 connection, const void *data, u32 size); // what fits now, 0 = full, -1 = error
s32  net_tcp_receive(s32 connection, void *buffer, u32 capacity);   // bytes, 0 = nothing yet, -1 = closed
void net_tcp_close(s32 connection);

// ---- waiting ----------------------------------------------------------------

// Each watched socket has a tag; net_wait sleeps until one of them has
// something to read (or the timeout passes) and returns the tags of those
// that do. Closing a socket stops watching it.
b32 net_watch(s32 handle, u64 tag);      // a TCP connection or listener
b32 net_watch_udp(s32 socket, u64 tag);  // a socket from net_udp_open
u32 net_wait(u32 timeout_ms, u64 *ready, u32 capacity);

#endif
