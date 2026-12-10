#pragma once

#include <cstdint>
#include <optional>
#include <string>

/** What this program is on the network. Offline when the command line names no role */
enum class NetworkRole : std::uint8_t
{
    Offline,
    Server,
    Client,
};

/**
 * @par Client Only
 * A fake network that GNS applies to the packets this program receives, from --fake-network
 * lag,jitterAverage,jitterMax,loss. It makes loopback behave like a real network for testing.
 * @warning GNS applies it to every connection in the program, so a server never takes it
 * @remarks @c DOCS::Netcode
 */
struct FakeNetworkSettings
{
    /** Delay added to every packet, in milliseconds */
    std::int32_t lagMs;
    /** Mean of the random extra delay added to each packet, in milliseconds. 0 turns jitter off */
    float jitterAverageMs;
    /** Cap on that random extra delay, in milliseconds. At or above jitterAverageMs */
    float jitterMaxMs;
    /** Share of packets thrown away, from 0 to 100 */
    float lossPercent;
};


/**
 * The network part of the command line. SceneManager sets it on each new World before OnCreate,
 * so a scene picks its systems from it.
 * @remarks @c DOCS::Resource @c DOCS::Netcode
 */
struct NetworkSettings
{
    /** Server with --server, Client with --connect, Offline with neither */
    NetworkRole role = NetworkRole::Offline;
    /** The server's host for a client, such as "127.0.0.1". Empty for the other roles */
    std::string host;
    /** Where a server listens, or where a client connects. 0 when offline */
    std::uint16_t port = 0;
    /** The fake network from --fake-network. Empty without the flag, and always empty for a server */
    std::optional<FakeNetworkSettings> fakeNetwork;
};



