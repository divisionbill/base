// Tests of net/: the backend of the platform it is built for, over the real
// loopback. Addresses, UDP between two sockets of this process, the
// simulated lag, jitter and loss, waiting, and a TCP connection.

#include "base/core.h"
#include "net/net.h"
#include "os/os.h"
#include "tests/test.h"

#ifdef _WIN32
#include "os/win32/os.cpp"
#include "net/win32/net.cpp"
#else
#include "os/linux/os.cpp"
#include "net/linux/net.cpp"
#endif

#define TEST_TCP_PORT 47231

// Receives one packet, waiting up to `wait_ms` for it: its size, 0 when none came.
static u32 receive_within(s32 socket, u32 wait_ms, NetAddress *from, void *buffer, u32 capacity)
{
    u64 until = os_now_us() + (u64)wait_ms * 1000;
    u32 result = 0;
    while (!result && os_now_us() < until)
    {
        result = net_udp_receive(socket, from, buffer, capacity);
        if (!result)
            os_sleep_us(500);
    }

    return result;
}

static NetAddress loopback(u16 port)
{
    NetAddress result = {};
    result.family = NET_FAMILY_IPV4;
    result.port = port;
    result.ip[0] = 127;
    result.ip[3] = 1;

    return result;
}

static void test_addresses(void)
{
    NetAddress a = {};
    CHECK(net_resolve("127.0.0.1:4000", &a));
    CHECK(a.family == NET_FAMILY_IPV4 && a.port == 4000);
    char text[64];
    net_format_address(&a, text, sizeof(text));
    CHECK(strcmp(text, "127.0.0.1:4000") == 0);

    NetAddress b = loopback(4000);
    CHECK(net_address_equal(&a, &b));
    b.port = 4001;
    CHECK(!net_address_equal(&a, &b));

    CHECK(net_resolve("localhost:80", &b));
    CHECK(!net_resolve("no port", &b));

    NetAddress local = {};
    CHECK(net_local_address(&a, &local));
    CHECK(local.family == NET_FAMILY_IPV4 && local.ip[0] == 127 && local.port == 0);
}

static void test_udp(void)
{
    s32 a = net_udp_open(0);
    s32 b = net_udp_open(0);
    CHECK(a >= 0 && b >= 0 && a != b);
    u16 port_a = net_udp_port(a);
    u16 port_b = net_udp_port(b);
    CHECK(port_a && port_b && port_a != port_b);

    NetAddress to_b = loopback(port_b);
    NetAddress from = {};
    char       buffer[NET_PACKET_MAX];
    CHECK(net_udp_receive(b, &from, buffer, sizeof(buffer)) == 0);

    net_udp_send(a, &to_b, "hello", 5);
    u32 size = receive_within(b, 1000, &from, buffer, sizeof(buffer));
    CHECK(size == 5 && memcmp(buffer, "hello", 5) == 0);
    CHECK(from.port == port_a);

    // A closed socket's slot is used again.
    net_udp_close(a);
    s32 again = net_udp_open(0);
    CHECK(again == a);
    net_udp_close(again);
    net_udp_close(b);
}

static void test_simulate(void)
{
    s32        a = net_udp_open(0);
    s32        b = net_udp_open(0);
    NetAddress to_b = loopback(net_udp_port(b));
    NetAddress from = {};
    u8         buffer[NET_PACKET_MAX];

    // Lag: nothing before its time, then the packet.
    net_udp_simulate(b, 60, 0, 0);
    net_udp_send(a, &to_b, "late", 4);
    os_sleep_us(10000);
    CHECK(net_udp_receive(b, &from, buffer, sizeof(buffer)) == 0);
    CHECK(receive_within(b, 1000, &from, buffer, sizeof(buffer)) == 4);

    // Jitter reorders but loses nothing; every packet comes once.
    net_udp_simulate(b, 0, 30, 0);
    for (u8 i = 0; i < 20; i++)
        net_udp_send(a, &to_b, &i, 1);
    u32 seen = 0;
    u32 count = 0;
    while (receive_within(b, 200, &from, buffer, sizeof(buffer)) == 1)
    {
        seen |= 1u << buffer[0];
        count++;
    }
    CHECK(count == 20 && seen == 0xFFFFF);

    // Full loss: nothing arrives. Turned off, packets come straight through.
    net_udp_simulate(b, 0, 0, 100);
    net_udp_send(a, &to_b, "gone", 4);
    CHECK(receive_within(b, 100, &from, buffer, sizeof(buffer)) == 0);
    net_udp_simulate(b, 0, 0, 0);
    net_udp_send(a, &to_b, "back", 4);
    CHECK(receive_within(b, 1000, &from, buffer, sizeof(buffer)) == 4);

    net_udp_close(a);
    net_udp_close(b);
}

static void test_wait(void)
{
    s32        a = net_udp_open(0);
    s32        b = net_udp_open(0);
    NetAddress to_b = loopback(net_udp_port(b));
    CHECK(net_watch_udp(b, 7));

    u64 ready[4];
    CHECK(net_wait(10, ready, 4) == 0);
    net_udp_send(a, &to_b, "x", 1);
    u32 count = net_wait(1000, ready, 4);
    CHECK(count == 1 && ready[0] == 7);

    net_udp_close(a);
    net_udp_close(b);
}

static void test_tcp(void)
{
    s32 listener = net_tcp_listen(TEST_TCP_PORT);
    CHECK(listener >= 0);
    if (listener < 0)
        return;

    NetAddress to = loopback(TEST_TCP_PORT);
    s32        client = net_tcp_connect(&to);
    CHECK(client >= 0);
    s32 server = -1;
    for (u32 i = 0; i < 1000 && server < 0; i++)
    {
        server = net_tcp_accept(listener);
        if (server < 0)
            os_sleep_us(1000);
    }
    CHECK(server >= 0);

    CHECK(net_tcp_send(client, "ping", 4));
    char got[8] = {};
    s32  size = 0;
    for (u32 i = 0; i < 1000 && size == 0; i++)
    {
        size = net_tcp_receive(server, got, sizeof(got));
        if (size == 0)
            os_sleep_us(1000);
    }
    CHECK(size == 4 && memcmp(got, "ping", 4) == 0);

    net_tcp_close(client);
    s32 closed = 0;
    for (u32 i = 0; i < 1000 && closed == 0; i++)
    {
        closed = net_tcp_receive(server, got, sizeof(got));
        if (closed == 0)
            os_sleep_us(1000);
    }
    CHECK(closed == -1);
    net_tcp_close(server);
    net_tcp_close(listener);
}

int main(void)
{
    test_addresses();
    test_udp();
    test_simulate();
    test_wait();
    test_tcp();
    int result = test_report("net_test");

    return result;
}
