// Network layer, Windows: non-blocking Winsock sockets, and WSAPoll for
// waiting on them. Link ws2_32. See net/net.h.

#include "net/net.h"
#include "net/simulate.h"
#include "os/os.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#define NET_WIN32_WATCH_MAX 64

struct NetWin32Udp
{
    b32           used;
    SOCKET        socket;
    NetSimulation sim;
};

struct NetWin32
{
    b32         started; // WSAStartup done
    NetWin32Udp udp[NET_UDP_MAX];

    SOCKET watched[NET_WIN32_WATCH_MAX];
    u64    watched_tag[NET_WIN32_WATCH_MAX];
    u32    watched_count;
};

static NetWin32 net_win32;

static void net_win32_start(void)
{
    if (net_win32.started)
        return;

    WSADATA data;
    WSAStartup(MAKEWORD(2, 2), &data);
    net_win32.started = true;
}

static sockaddr_in net_win32_to_sockaddr(const NetAddress *a)
{
    sockaddr_in result = {};
    result.sin_family = AF_INET;
    result.sin_port = htons(a->port);
    memcpy(&result.sin_addr, a->ip, 4);

    return result;
}

static NetAddress net_win32_from_sockaddr(const sockaddr_in *s)
{
    NetAddress result = {};
    result.family = NET_FAMILY_IPV4;
    result.port = ntohs(s->sin_port);
    memcpy(result.ip, &s->sin_addr, 4);

    return result;
}

static NetWin32Udp *net_win32_udp(s32 socket)
{
    ASSERT(socket >= 0 && socket < NET_UDP_MAX && net_win32.udp[socket].used);
    NetWin32Udp *result = &net_win32.udp[socket];

    return result;
}

static void net_win32_nonblocking(SOCKET s)
{
    u_long one = 1;
    ioctlsocket(s, (long)FIONBIO, &one);
}

static void net_win32_no_delay(SOCKET s)
{
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
}

static void net_win32_unwatch(SOCKET s)
{
    NetWin32 *n = &net_win32;
    for (u32 i = 0; i < n->watched_count; i++)
    {
        if (n->watched[i] == s)
        {
            n->watched_count--;
            n->watched[i] = n->watched[n->watched_count];
            n->watched_tag[i] = n->watched_tag[n->watched_count];
            break;
        }
    }
}

// ---- addresses --------------------------------------------------------------

b32 net_resolve(const char *text, NetAddress *out)
{
    net_win32_start();

    char        host[256];
    const char *colon = strrchr(text, ':');
    if (!colon || (usize)(colon - text) >= sizeof(host))
        return false;
    usize host_size = (usize)(colon - text);
    memcpy(host, text, host_size);
    host[host_size] = 0;

    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo *found = 0;
    if (getaddrinfo(host, colon + 1, &hints, &found) != 0 || !found)
        return false;
    *out = net_win32_from_sockaddr((sockaddr_in *)found->ai_addr);
    freeaddrinfo(found);

    return true;
}

// A connected UDP socket sends nothing: the system just picks the route.
b32 net_local_address(const NetAddress *toward, NetAddress *out)
{
    net_win32_start();
    SOCKET probe = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (probe == INVALID_SOCKET)
        return false;

    b32         result = false;
    sockaddr_in target = net_win32_to_sockaddr(toward);
    if (connect(probe, (sockaddr *)&target, sizeof(target)) == 0)
    {
        sockaddr_in local = {};
        int         length = sizeof(local);
        if (getsockname(probe, (sockaddr *)&local, &length) == 0)
        {
            *out = net_win32_from_sockaddr(&local);
            out->port = 0;
            result = true;
        }
    }
    closesocket(probe);

    return result;
}

// ---- UDP --------------------------------------------------------------------

s32 net_udp_open(u16 port)
{
    net_win32_start();
    s32 slot = 0;
    while (slot < NET_UDP_MAX && net_win32.udp[slot].used)
        slot++;
    if (slot == NET_UDP_MAX)
        return -1;

    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET)
        return -1;
    net_win32_nonblocking(s);

    // A UDP socket on Windows reports an earlier send's ICMP "port
    // unreachable" as a failed receive; that is not an error here.
    DWORD off = 0;
    DWORD unused = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12) /* SIO_UDP_CONNRESET */, &off, sizeof(off), 0, 0, &unused, 0, 0);

    sockaddr_in bind_to = {};
    bind_to.sin_family = AF_INET;
    bind_to.sin_port = htons(port);
    bind_to.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (sockaddr *)&bind_to, sizeof(bind_to)) != 0)
    {
        closesocket(s);
        return -1;
    }

    NetWin32Udp *udp = &net_win32.udp[slot];
    *udp = {};
    udp->used = true;
    udp->socket = s;

    return slot;
}

u16 net_udp_port(s32 socket)
{
    sockaddr_in bound = {};
    int         length = sizeof(bound);
    getsockname(net_win32_udp(socket)->socket, (sockaddr *)&bound, &length);
    u16 result = ntohs(bound.sin_port);

    return result;
}

void net_udp_close(s32 socket)
{
    NetWin32Udp *udp = net_win32_udp(socket);
    net_win32_unwatch(udp->socket);
    closesocket(udp->socket);
    net_simulation_free(&udp->sim);
    *udp = {};
}

void net_udp_send(s32 socket, const NetAddress *to, const void *data, u32 size)
{
    sockaddr_in target = net_win32_to_sockaddr(to);
    sendto(net_win32_udp(socket)->socket, (const char *)data, (int)size, 0, (sockaddr *)&target, sizeof(target));
}

void net_udp_simulate(s32 socket, u32 lag_ms, u32 jitter_ms, u32 loss_percent)
{
    net_simulation_set(&net_win32_udp(socket)->sim, lag_ms, jitter_ms, loss_percent);
}

u32 net_udp_receive(s32 socket, NetAddress *from, void *buffer, u32 capacity)
{
    NetWin32Udp *udp = net_win32_udp(socket);
    if (!net_simulation_active(&udp->sim))
    {
        sockaddr_in source = {};
        int         length = sizeof(source);
        int         size = recvfrom(udp->socket, (char *)buffer, (int)capacity, 0, (sockaddr *)&source, &length);
        if (size <= 0)
            return 0;
        *from = net_win32_from_sockaddr(&source);
        u32 result = (u32)size;

        return result;
    }

    // Everything waiting in the socket goes to the simulation first.
    u64 now = os_now_us();
    for (;;)
    {
        u8          data[NET_PACKET_MAX];
        sockaddr_in source = {};
        int         length = sizeof(source);
        int         size = recvfrom(udp->socket, (char *)data, (int)sizeof(data), 0, (sockaddr *)&source, &length);
        if (size <= 0)
            break;
        NetAddress source_address = net_win32_from_sockaddr(&source);
        net_simulation_hold(&udp->sim, now, &source_address, data, (u32)size);
    }
    u32 result = net_simulation_release(&udp->sim, now, from, buffer, capacity);

    return result;
}

// ---- TCP --------------------------------------------------------------------

s32 net_tcp_connect(const NetAddress *to)
{
    net_win32_start();
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET)
        return -1;
    sockaddr_in a = net_win32_to_sockaddr(to);
    if (connect(s, (sockaddr *)&a, sizeof(a)) != 0)
    {
        closesocket(s);
        return -1;
    }
    net_win32_no_delay(s);
    net_win32_nonblocking(s);

    return (s32)s;
}

s32 net_tcp_connect_start(const NetAddress *to)
{
    net_win32_start();
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET)
        return -1;
    net_win32_nonblocking(s);
    sockaddr_in a = net_win32_to_sockaddr(to);
    if (connect(s, (sockaddr *)&a, sizeof(a)) != 0 && WSAGetLastError() != WSAEWOULDBLOCK)
    {
        closesocket(s);
        return -1;
    }
    net_win32_no_delay(s);

    return (s32)s;
}

// Windows reports a refused connection as an error or hang-up on the socket,
// a made one as writable.
s32 net_tcp_connect_check(s32 connection)
{
    WSAPOLLFD wait = { (SOCKET)connection, POLLWRNORM, 0 };
    if (WSAPoll(&wait, 1, 0) <= 0)
        return 0;

    s32 result = (wait.revents & (POLLERR | POLLHUP)) ? -1 : 1;

    return result;
}

s32 net_tcp_listen(u16 port)
{
    net_win32_start();
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET)
        return -1;

    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (sockaddr *)&a, sizeof(a)) != 0 || listen(s, 128) != 0)
    {
        closesocket(s);
        return -1;
    }
    net_win32_nonblocking(s);

    return (s32)s;
}

s32 net_tcp_accept(s32 listener)
{
    SOCKET s = accept((SOCKET)listener, 0, 0);
    if (s == INVALID_SOCKET)
        return -1;
    net_win32_no_delay(s);
    net_win32_nonblocking(s);

    return (s32)s;
}

b32 net_tcp_send(s32 connection, const void *data, u32 size)
{
    const u8 *at = (const u8 *)data;
    while (size)
    {
        int sent = send((SOCKET)connection, (const char *)at, (int)size, 0);
        if (sent > 0)
        {
            at += sent;
            size -= (u32)sent;
            continue;
        }
        if (sent < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
        {
            WSAPOLLFD wait = { (SOCKET)connection, POLLWRNORM, 0 };
            WSAPoll(&wait, 1, 100);
            continue;
        }
        return false;
    }

    return true;
}

s32 net_tcp_send_some(s32 connection, const void *data, u32 size)
{
    int sent = send((SOCKET)connection, (const char *)data, (int)size, 0);
    if (sent >= 0)
        return sent;
    if (WSAGetLastError() == WSAEWOULDBLOCK)
        return 0;

    return -1;
}

s32 net_tcp_receive(s32 connection, void *buffer, u32 capacity)
{
    int got = recv((SOCKET)connection, (char *)buffer, (int)capacity, 0);
    if (got > 0)
        return got;
    if (got < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
        return 0;

    return -1;
}

void net_tcp_close(s32 connection)
{
    if (connection < 0)
        return;

    net_win32_unwatch((SOCKET)connection);
    closesocket((SOCKET)connection);
}

// ---- waiting ----------------------------------------------------------------

static b32 net_win32_watch(SOCKET s, u64 tag)
{
    NetWin32 *n = &net_win32;
    if (n->watched_count == NET_WIN32_WATCH_MAX)
        return false;

    n->watched[n->watched_count] = s;
    n->watched_tag[n->watched_count] = tag;
    n->watched_count++;

    return true;
}

b32 net_watch(s32 handle, u64 tag)
{
    b32 result = net_win32_watch((SOCKET)handle, tag);

    return result;
}

b32 net_watch_udp(s32 socket, u64 tag)
{
    b32 result = net_win32_watch(net_win32_udp(socket)->socket, tag);

    return result;
}

u32 net_wait(u32 timeout_ms, u64 *ready, u32 capacity)
{
    NetWin32 *n = &net_win32;
    u32       result = 0;
    if (n->watched_count == 0)
    {
        Sleep(timeout_ms);
        return result;
    }

    WSAPOLLFD polls[NET_WIN32_WATCH_MAX];
    for (u32 i = 0; i < n->watched_count; i++)
    {
        polls[i].fd = n->watched[i];
        polls[i].events = POLLRDNORM;
        polls[i].revents = 0;
    }
    if (WSAPoll(polls, n->watched_count, (INT)timeout_ms) <= 0)
        return result;

    for (u32 i = 0; i < n->watched_count && result < capacity; i++)
        if (polls[i].revents)
            ready[result++] = n->watched_tag[i];

    return result;
}
