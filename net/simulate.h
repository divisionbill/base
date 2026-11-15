#ifndef NET_SIMULATE_H
#define NET_SIMULATE_H

// What both backends share for net_udp_simulate: received packets wait here
// until their time comes, and some never come. Internal to net/: a program
// uses net_udp_simulate.

#include "base/core.h"
#include "net/net.h"
#include "os/os.h"

#define NET_DELAY_SLOTS 1024 // packets held at once per socket; more are dropped

struct NetDelayed
{
    u64        release_us;
    u32        order; // arrival order, so equal release times keep it
    u32        size;
    NetAddress from;
    u8         data[NET_PACKET_MAX];
};

struct NetSimulation
{
    u32         lag_ms;
    u32         jitter_ms;
    u32         loss_percent;
    u32         rng;
    u32         next_order;
    NetDelayed *delayed; // NET_DELAY_SLOTS of them, from os_alloc on first use
    u32         count;
};

inline void net_simulation_set(NetSimulation *sim, u32 lag_ms, u32 jitter_ms, u32 loss_percent)
{
    sim->lag_ms = lag_ms;
    sim->jitter_ms = jitter_ms;
    sim->loss_percent = MIN(loss_percent, 100u);
    if (!sim->rng)
    {
        os_random(&sim->rng, sizeof(sim->rng));
        sim->rng |= 1;
    }
}

// Whether received packets go through the simulation: while it is on, and
// until the packets it holds are out after it is turned off.
inline b32 net_simulation_active(const NetSimulation *sim)
{
    b32 result = sim->lag_ms || sim->jitter_ms || sim->loss_percent || sim->count;

    return result;
}

inline u32 net_simulation_random(NetSimulation *sim)
{
    u32 x = sim->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    sim->rng = x;

    return x;
}

// A packet just received: dropped, or held until its release time.
inline void net_simulation_hold(NetSimulation *sim, u64 now_us, const NetAddress *from, const void *data, u32 size)
{
    if (sim->loss_percent && net_simulation_random(sim) % 100 < sim->loss_percent)
        return;
    if (!sim->delayed)
    {
        sim->delayed = (NetDelayed *)os_alloc(sizeof(NetDelayed) * NET_DELAY_SLOTS);
        if (!sim->delayed)
            return;
    }
    if (sim->count == NET_DELAY_SLOTS)
        return;

    u32         jitter = sim->jitter_ms ? net_simulation_random(sim) % (sim->jitter_ms + 1) : 0;
    NetDelayed *d = &sim->delayed[sim->count++];
    d->release_us = now_us + (u64)(sim->lag_ms + jitter) * 1000;
    d->order = sim->next_order++;
    d->from = *from;
    d->size = MIN(size, (u32)NET_PACKET_MAX);
    memcpy(d->data, data, d->size);
}

// The held packet that is due first, if one is due now: its size, else 0.
inline u32 net_simulation_release(NetSimulation *sim, u64 now_us, NetAddress *from, void *buffer, u32 capacity)
{
    u32 due = sim->count;
    for (u32 i = 0; i < sim->count; i++)
    {
        NetDelayed *d = &sim->delayed[i];
        if (d->release_us > now_us)
            continue;
        if (due == sim->count || d->release_us < sim->delayed[due].release_us ||
            (d->release_us == sim->delayed[due].release_us && (s32)(d->order - sim->delayed[due].order) < 0))
            due = i;
    }

    u32 result = 0;
    if (due < sim->count)
    {
        NetDelayed *d = &sim->delayed[due];
        *from = d->from;
        result = MIN(d->size, capacity);
        memcpy(buffer, d->data, result);
        sim->delayed[due] = sim->delayed[--sim->count];
    }

    return result;
}

inline void net_simulation_free(NetSimulation *sim)
{
    if (sim->delayed)
        os_free(sim->delayed, sizeof(NetDelayed) * NET_DELAY_SLOTS);
    *sim = {};
}

#endif
