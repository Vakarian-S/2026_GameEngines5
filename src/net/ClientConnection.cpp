#include "net/ClientConnection.h"

#include <stdexcept>
#include <steam/steamnetworkingsockets.h>

namespace
{
    /** How many messages one GNS call hands back at most. Receive loops until fewer come back */
    constexpr int kReceiveBatch = 64;
}

NET::ClientConnection::ClientConnection(const std::string& address)
{
    SteamNetworkingIPAddr serverAddress{};
    if (!serverAddress.ParseString(address.c_str()) || serverAddress.m_port == 0)
    {
        throw std::invalid_argument("not an address with a port: \"" + address + "\"");
    }
    serverGNSConnectionHandle = SteamNetworkingSockets()->ConnectByIPAddress(serverAddress, 0, nullptr);
}

NET::ClientConnection::~ClientConnection()
{
    SteamNetworkingSockets()->CloseConnection(serverGNSConnectionHandle, 0, nullptr, false);
}

std::optional<NET::ConnectionStats> NET::ClientConnection::GetConnectionStats() const
{
    SteamNetConnectionRealTimeStatus_t status{};
    const EResult result = SteamNetworkingSockets()->GetConnectionRealTimeStatus(serverGNSConnectionHandle, &status, 0, nullptr);
    if (result != k_EResultOK) return std::nullopt;
    return NET::ConnectionStats{
        .pingMs = status.m_nPing,
        .deliveredLocal = status.m_flConnectionQualityLocal,
        .inBytesPerSecond = status.m_flInBytesPerSec,
        .outBytesPerSecond = status.m_flOutBytesPerSec
    };
}

bool NET::ClientConnection::Send(const std::span<const std::byte> bytes, const NetSendMode netSendMode)
{
    const EResult result = SteamNetworkingSockets()->SendMessageToConnection(
        serverGNSConnectionHandle,
        bytes.data(),
        static_cast<std::uint32_t>(bytes.size()),
        netSendMode == NetSendMode::Reliable ? k_nSteamNetworkingSend_Reliable : k_nSteamNetworkingSend_UnreliableNoNagle,
        nullptr);
    return result == k_EResultOK;
}

std::size_t NET::ClientConnection::Receive(std::vector<ReceivedNetMessage>& out)
{
    std::size_t added = 0;
    SteamNetworkingMessage_t* messages[kReceiveBatch];
    while (true)
    {
        const int count = SteamNetworkingSockets()->ReceiveMessagesOnConnection(
            serverGNSConnectionHandle, messages, kReceiveBatch);
        for (int i = 0; i < count; ++i)
        {
            const auto* data = static_cast<const std::byte*>(messages[i]->m_pData);
            out.push_back({
                .gnsConnectionHandle = messages[i]->m_conn,
                .bytes = {data, data + messages[i]->m_cbSize}
            });
            messages[i]->Release();
        }
        added += count > 0 ? count : 0;
        if (count < kReceiveBatch) return added;
    }
}
