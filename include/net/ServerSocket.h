#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
#include <optional>

#include "net/ConnectionStats.h"
#include "net/NetMessages.h"

namespace NET
{
    /**
     * @par Server Only
     * A server's listen socket and the poll group that holds every client it accepted. Both close when it's destroyed,
     * which also drops every client
     * @remarks @c DOCS::Resource @c DOCS::Netcode
     */
    class ServerSocket
    {
    public:
        /** Listen on every local address at port. Throws std::runtime_error when the port cannot be opened */
        explicit ServerSocket(std::uint16_t port);
        /** Closes the listen socket, which closes every accepted client, then the poll group */
        ~ServerSocket();

        /* Owns GNS handles, so it is never copied or moved */
        ServerSocket(const ServerSocket&) = delete;
        ServerSocket& operator=(const ServerSocket&) = delete;
        ServerSocket(ServerSocket&&) = delete;
        ServerSocket& operator=(ServerSocket&&) = delete;

        /** 
         * The listen socket's number, which ConnectionEvent::listenSocket carries for this server's clients
         * @return number of the current listen socket
         */
        [[nodiscard]] std::uint32_t GetListenSocket() const { return listenSocket; }

        /**
         * Accepts a connecting client and adds it to the poll group. Returns false when GNS refuses
         * @param gnsConnectionHandle Connection handle of the connection to accept
         * @return false when GNS refuses the connection or cannot add it to the poll group. 
         */
        bool Accept(std::uint32_t gnsConnectionHandle) const;

        /**
         * Sends a message to a given GNS Connection Handle with the given message mode
         * @param gnsConnectionHandle Connection handle to send the bytes onto
         * @param bytes The Data to send
         * @param netSendMode Message send mode, reliable or unreliable
         * @return false if the send was not successful.
         */
        bool Send(std::uint32_t gnsConnectionHandle, std::span<const std::byte> bytes, NetSendMode netSendMode);

        /**
         * Closes one client's connection and frees its handle. GNS reports no more events for it
         * @param gnsConnectionHandle Connection handle to close
         * @param reason text the client sees as the end reason, or null
         */
        void Close(std::uint32_t gnsConnectionHandle, const char* reason);

        /**
         * Given a GNS Connection handle, set that handle's user data to an arbitrary int64 value.
         * @param gnsConnectionHandle Connection handle to set the data into
         * @param userData int64 field containing the data we want to insert
         * @return false if the handle is invalid
         */
        bool SetUserData(std::uint32_t gnsConnectionHandle, std::int64_t userData);

        /**
         * Given a GNS Connection handle, get that handle's user data
         * @param gnsConnectionHandle Connection handle to read
         * @return The connection handle's user data. Returns -1 if no data is found or the handle is invalid
         */
        std::int64_t GetUserData(std::uint32_t gnsConnectionHandle);

        /**
         * Asks GNS how many bytes of message data fit in one UDP packet on this connection. A bigger message is
         * split across several packets, and an unreliable one is lost whole if any packet is lost.
         * @param gnsConnectionHandle the connection to ask about
         * @return the bytes that fit in one packet, or 0 when GNS cannot tell
         */
        std::int32_t GetMaxUnfragmentedBytes(std::uint32_t gnsConnectionHandle) const;

        /**
         * Asks for the real time connection status of a given GNS connection
         * @param gnsConnectionHandle the connection to ask about
         * @return @c ConnectionStats object with all the data requested or nothing if GNS fails
         */
        std::optional<NET::ConnectionStats> GetConnectionStats(std::uint32_t gnsConnectionHandle) const;

        /**
         * Takes the current Poll group of connection and retrieves all of its messages, storing it on our own vector of
         * ReceivedNetMessages and releasing the GNS message after the copy.
         * @param out Reference to the vector where we are storing the messages
         * @return The number of messages received.
         */
        std::size_t Receive(std::vector<ReceivedNetMessage>& out) const;

    private:
        /** Handle used to identify a GNS Listen Socket. */
        std::uint32_t listenSocket = 0;
        /** Handle used to identify a GNS Poll group.\n A poll group is a set of connections that can be polled efficiently */
        std::uint32_t pollGroup = 0;
    };
}
