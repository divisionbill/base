// Network layer, Linux: non-blocking BSD sockets, and epoll for waiting on
// them. See net/net.h.

#include "net/net.h"
#include "net/simulate.h"
#include "os/os.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

struct NetLinuxUdp
{
    b32           used;
    int           fd;
    NetSimulation sim;
};

struct NetLinux
{
    int         epoll; // for net_watch / net_wait, made on first use
    NetLinuxUdp udp[NET_UDP_MAX];
};

static NetLinux net_linux;

static sockaddr_in net_linux_to_sockaddr(const NetAddress *a)
{
    sockaddr_in result = {};
    result.sin_family = AF_INET;
    result.sin_port = htons(a->port);
    memcpy(&result.sin_addr, a->ip, 4);

    return result;
}

static NetAddress net_linux_from_sockaddr(const sockaddr_in *s)
{
    NetAddress result = {};
    result.family = NET_FAMILY_IPV4;
    result.port = ntohs(s->sin_port);
    memcpy(result.ip, &s->sin_addr, 4);

    return result;
}

static NetLinuxUdp *net_linux_udp(s32 socket)
{
    ASSERT(socket >= 0 && socket < NET_UDP_MAX && net_linux.udp[socket].used);
    NetLinuxUdp *result = &net_linux.udp[socket];

    return result;
}

static void net_linux_no_delay(int fd)
{
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
}

// ---- addresses --------------------------------------------------------------

b32 net_resolve(const char *text, NetAddress *out)
{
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
    *out = net_linux_from_sockaddr((sockaddr_in *)found->ai_addr);
    freeaddrinfo(found);

    return true;
}

// A connected UDP socket sends nothing: the kernel just picks the route.
b32 net_local_address(const NetAddress *toward, NetAddress *out)
{
    int probe = socket(AF_INET, SOCK_DGRAM, 0);
    if (probe < 0)
        return false;

    b32         result = false;
    sockaddr_in target = net_linux_to_sockaddr(toward);
    if (connect(probe, (sockaddr *)&target, sizeof(target)) == 0)
    {
        sockaddr_in local = {};
        socklen_t   length = sizeof(local);
        if (getsockname(probe, (sockaddr *)&local, &length) == 0)
        {
            *out = net_linux_from_sockaddr(&local);
            out->port = 0;
            result = true;
        }
    }
    close(probe);

    return result;
}

// ---- UDP --------------------------------------------------------------------

s32 net_udp_open(u16 port)
{
    s32 slot = 0;
    while (slot < NET_UDP_MAX && net_linux.udp[slot].used)
        slot++;
    if (slot == NET_UDP_MAX)
        return -1;

    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return -1;
    sockaddr_in bind_to = {};
    bind_to.sin_family = AF_INET;
    bind_to.sin_port = htons(port);
    bind_to.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (sockaddr *)&bind_to, sizeof(bind_to)) != 0)
    {
        close(fd);
        return -1;
    }

    NetLinuxUdp *udp = &net_linux.udp[slot];
    *udp = {};
    udp->used = true;
    udp->fd = fd;

    return slot;
}

u16 net_udp_port(s32 socket)
{
    sockaddr_in bound = {};
    socklen_t   length = sizeof(bound);
    getsockname(net_linux_udp(socket)->fd, (sockaddr *)&bound, &length);
    u16 result = ntohs(bound.sin_port);

    return result;
}

void net_udp_close(s32 socket)
{
    NetLinuxUdp *udp = net_linux_udp(socket);
    close(udp->fd); // also leaves the epoll set
    net_simulation_free(&udp->sim);
    *udp = {};
}

void net_udp_send(s32 socket, const NetAddress *to, const void *data, u32 size)
{
    sockaddr_in target = net_linux_to_sockaddr(to);
    sendto(net_linux_udp(socket)->fd, data, size, 0, (sockaddr *)&target, sizeof(target));
}

void net_udp_simulate(s32 socket, u32 lag_ms, u32 jitter_ms, u32 loss_percent)
{
    net_simulation_set(&net_linux_udp(socket)->sim, lag_ms, jitter_ms, loss_percent);
}

u32 net_udp_receive(s32 socket, NetAddress *from, void *buffer, u32 capacity)
{
    NetLinuxUdp *udp = net_linux_udp(socket);
    if (!net_simulation_active(&udp->sim))
    {
        sockaddr_in source = {};
        socklen_t   length = sizeof(source);
        ssize_t     size = recvfrom(udp->fd, buffer, capacity, 0, (sockaddr *)&source, &length);
        if (size <= 0)
            return 0;
        *from = net_linux_from_sockaddr(&source);
        u32 result = (u32)size;

        return result;
    }

    // Everything waiting in the socket goes to the simulation first.
    u64 now = os_now_us();
    for (;;)
    {
        u8          data[NET_PACKET_MAX];
        sockaddr_in source = {};
        socklen_t   length = sizeof(source);
        ssize_t     size = recvfrom(udp->fd, data, sizeof(data), 0, (sockaddr *)&source, &length);
        if (size <= 0)
            break;
        NetAddress source_address = net_linux_from_sockaddr(&source);
        net_simulation_hold(&udp->sim, now, &source_address, data, (u32)size);
    }
    u32 result = net_simulation_release(&udp->sim, now, from, buffer, capacity);

    return result;
}

// ---- TCP --------------------------------------------------------------------

s32 net_tcp_connect(const NetAddress *to)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    sockaddr_in a = net_linux_to_sockaddr(to);
    if (connect(fd, (sockaddr *)&a, sizeof(a)) != 0)
    {
        close(fd);
        return -1;
    }
    net_linux_no_delay(fd);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);

    return fd;
}

s32 net_tcp_connect_start(const NetAddress *to)
{
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return -1;
    sockaddr_in a = net_linux_to_sockaddr(to);
    if (connect(fd, (sockaddr *)&a, sizeof(a)) != 0 && errno != EINPROGRESS)
    {
        close(fd);
        return -1;
    }
    net_linux_no_delay(fd);

    return fd;
}

s32 net_tcp_connect_check(s32 connection)
{
    pollfd wait = { connection, POLLOUT, 0 };
    if (poll(&wait, 1, 0) <= 0)
        return 0;

    int       error = 0;
    socklen_t length = sizeof(error);
    getsockopt(connection, SOL_SOCKET, SO_ERROR, &error, &length);
    s32 result = error == 0 ? 1 : -1;

    return result;
}

s32 net_tcp_listen(u16 port)
{
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return -1;

    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (sockaddr *)&a, sizeof(a)) != 0 || listen(fd, 128) != 0)
    {
        close(fd);
        return -1;
    }

    return fd;
}

s32 net_tcp_accept(s32 listener)
{
    int fd = accept4(listener, 0, 0, SOCK_NONBLOCK);
    if (fd < 0)
        return -1;
    net_linux_no_delay(fd);

    return fd;
}

b32 net_tcp_send(s32 connection, const void *data, u32 size)
{
    const u8 *at = (const u8 *)data;
    while (size)
    {
        ssize_t sent = send(connection, at, size, MSG_NOSIGNAL);
        if (sent > 0)
        {
            at += sent;
            size -= (u32)sent;
            continue;
        }
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        {
            pollfd wait = { connection, POLLOUT, 0 };
            poll(&wait, 1, 100);
            continue;
        }
        return false;
    }

    return true;
}

s32 net_tcp_send_some(s32 connection, const void *data, u32 size)
{
    ssize_t sent = send(connection, data, size, MSG_NOSIGNAL);
    if (sent >= 0)
        return (s32)sent;
    if (errno == EAGAIN || errno == EWOULDBLOCK)
        return 0;

    return -1;
}

s32 net_tcp_receive(s32 connection, void *buffer, u32 capacity)
{
    ssize_t got = read(connection, buffer, capacity);
    if (got > 0)
        return (s32)got;
    if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        return 0;

    return -1;
}

void net_tcp_close(s32 connection)
{
    if (connection >= 0)
        close(connection);
}

// ---- waiting ----------------------------------------------------------------

static int net_linux_epoll(void)
{
    if (!net_linux.epoll)
        net_linux.epoll = epoll_create1(0);
    int result = net_linux.epoll;

    return result;
}

b32 net_watch(s32 handle, u64 tag)
{
    epoll_event e = {};
    e.events = EPOLLIN;
    e.data.u64 = tag;
    b32 result = epoll_ctl(net_linux_epoll(), EPOLL_CTL_ADD, handle, &e) == 0;

    return result;
}

b32 net_watch_udp(s32 socket, u64 tag)
{
    b32 result = net_watch(net_linux_udp(socket)->fd, tag);

    return result;
}

u32 net_wait(u32 timeout_ms, u64 *ready, u32 capacity)
{
    epoll_event events[64];
    int         max = (int)MIN(capacity, (u32)ARRAY_COUNT(events));
    int         count = epoll_wait(net_linux_epoll(), events, max, (int)timeout_ms);
    u32         result = 0;
    for (int i = 0; i < count; i++)
        ready[result++] = events[i].data.u64;

    return result;
}
