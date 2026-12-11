#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include <optional>

#include "net/ConnectionStats.h"
#include "net/NetMessages.h"

namespace NET
{
    /**
     * @par Client Only
     * A client's one connection to a server. It closes when destroyed
     * @remarks @c DOCS::Resource @c DOCS::Netcode
     */
    class ClientConnection
    {
    public:
        /**
         * Start connecting to address. such as "127.0.0.1:27020". Does not wait: A Connected ConnectionEvent says when
         * it is ready. Throws std::invalid_argument for an address GNS cannot read.
         * @param address address of the server to connect to
         */
        explicit ClientConnection(const std::string& address);

        /** Closes the connection, which the server sees as ClosedByPeer */
        ~ClientConnection();

        /* Owns a GNS handle, so it is never copied or moved */
        ClientConnection(const ClientConnection&) = delete;
        ClientConnection& operator=(const ClientConnection&) = delete;
        ClientConnection(ClientConnection&&) = delete;
        ClientConnection& operator=(ClientConnection&&) = delete;

        /** @return Handle of the connected server's GNS Connection */
        [[nodiscard]] std::uint32_t GetServerConnectionHandle() const { return serverGNSConnectionHandle; }
        
        /**
         * Asks for the real time connection status of this connection with the server
         * @return @c ConnectionStats object with all the data requested or nothing if GNS fails
         */
        std::optional<NET::ConnectionStats> GetConnectionStats() const;

        /**
         * Sends a message to the connected server's GNS Connection Handle with the given send mode.
         * @param bytes The Data to send
         * @param netSendMode Message send mode, reliable or unreliable
         * @return false if the send was not successful.
         */
        bool Send(std::span<const std::byte> bytes, NetSendMode netSendMode);

        /**
         * Retrieves all the messages received from the server's connection, storing them on our own vector of
         * ReceivedNetMessages and releasing the GNS message after the copy.
         * @param out Reference to the vector where we are storing the messages
         * @return The number of messages received.
         */
        std::size_t Receive(std::vector<ReceivedNetMessage>& out);

    private:
        /** Handle of the connected server's GNS Connection */
        std::uint32_t serverGNSConnectionHandle = 0;
    };
}
