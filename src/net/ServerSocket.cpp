#include "net/ServerSocket.h"

#include <stdexcept>
#include <string>
#include <steam/isteamnetworkingutils.h>

#include <steam/steamnetworkingsockets.h>

namespace
{
    /** How many messages one GNS call hands back at most. Receive loops until fewer come back */
    constexpr int kReceiveBatch = 64;
}

NET::ServerSocket::ServerSocket(const std::uint16_t port)
{
    SteamNetworkingIPAddr address{};
    address.Clear();
    address.m_port = port;
    listenSocket = SteamNetworkingSockets()->CreateListenSocketIP(address, 0, nullptr);
    if (listenSocket == k_HSteamListenSocket_Invalid)
    {
        throw std::runtime_error("could not listen on port " + std::to_string(port));
    }
    pollGroup = SteamNetworkingSockets()->CreatePollGroup();
}

NET::ServerSocket::~ServerSocket()
{
    SteamNetworkingSockets()->CloseListenSocket(listenSocket);
    SteamNetworkingSockets()->DestroyPollGroup(pollGroup);
}

bool NET::ServerSocket::Accept(const std::uint32_t gnsConnectionHandle) const
{
    if (SteamNetworkingSockets()->AcceptConnection(gnsConnectionHandle) != k_EResultOK) return false;
    return SteamNetworkingSockets()->SetConnectionPollGroup(gnsConnectionHandle, pollGroup);
}

bool NET::ServerSocket::Send(const std::uint32_t gnsConnectionHandle, const std::span<const std::byte> bytes,
                             const NetSendMode netSendMode)
{
    const EResult result = SteamNetworkingSockets()->SendMessageToConnection(
        gnsConnectionHandle,
        bytes.data(),
        static_cast<std::uint32_t>(bytes.size()),
        netSendMode == NetSendMode::Reliable
            ? k_nSteamNetworkingSend_Reliable
            : k_nSteamNetworkingSend_UnreliableNoNagle,
        nullptr);
    return result == k_EResultOK;
}

void NET::ServerSocket::Close(const std::uint32_t gnsConnectionHandle, const char* reason)
{
    /* Linger: GNS tries to send queued reliable messages before the close */
    SteamNetworkingSockets()->CloseConnection(gnsConnectionHandle, 0, reason, true);
}

bool NET::ServerSocket::SetUserData(const std::uint32_t gnsConnectionHandle, const std::int64_t userData)
{
    return SteamNetworkingSockets()->SetConnectionUserData(gnsConnectionHandle, userData);
}

std::int64_t NET::ServerSocket::GetUserData(const std::uint32_t gnsConnectionHandle)
{
    return SteamNetworkingSockets()->GetConnectionUserData(gnsConnectionHandle);
}

std::int32_t NET::ServerSocket::GetMaxUnfragmentedBytes(const std::uint32_t gnsConnectionHandle) const
{
    std::int32_t value = 0;
    ESteamNetworkingConfigDataType type{};
    /* In: the buffer's size. Out: the bytes GNS wrote */
    std::size_t size = sizeof(value);
    const ESteamNetworkingGetConfigValueResult result = SteamNetworkingUtils()->GetConfigValue(
        k_ESteamNetworkingConfig_MTU_DataSize, k_ESteamNetworkingConfig_Connection,
        static_cast<intptr_t>(gnsConnectionHandle), &type, &value, &size);
    /* OK is 1 and OKInherited is 2. Every failure is negative */
    return result > 0 ? value : 0;
}

std::optional<NET::ConnectionStats> NET::ServerSocket::GetConnectionStats(std::uint32_t gnsConnectionHandle) const
{
    SteamNetConnectionRealTimeStatus_t status{};
    const EResult result = SteamNetworkingSockets()->GetConnectionRealTimeStatus(gnsConnectionHandle, &status, 0, nullptr);
    if (result != k_EResultOK) return std::nullopt;
    return NET::ConnectionStats{
        .pingMs = status.m_nPing,
        .deliveredLocal = status.m_flConnectionQualityLocal,
        .inBytesPerSecond = status.m_flInBytesPerSec,
        .outBytesPerSecond = status.m_flOutBytesPerSec
    };
}

std::size_t NET::ServerSocket::Receive(std::vector<ReceivedNetMessage>& out) const
{
    std::size_t added = 0;
    SteamNetworkingMessage_t* messages[kReceiveBatch];
    while (true)
    {
        const int count = SteamNetworkingSockets()->ReceiveMessagesOnPollGroup(pollGroup, messages, kReceiveBatch);
        for (int i = 0; i < count; ++i)
        {
            const auto* data = static_cast<const std::byte*>(messages[i]->m_pData);
            out.push_back({
                .gnsConnectionHandle = messages[i]->m_conn,
                .bytes = {data, data + messages[i]->m_cbSize},
                .userData = messages[i]->m_nConnUserData
            });
            messages[i]->Release();
        }
        added += count > 0 ? count : 0;
        if (count < kReceiveBatch) return added;
    }
}
