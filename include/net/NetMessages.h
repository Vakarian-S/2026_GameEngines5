#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>
#include <concepts>

#include "ServerEntity.h"

namespace NET
{
    /**
     * Contains the data received from a message from GNS and its referenced connection. Copied into our struct so the messages from GNS
     * are released immediately
     */
    struct ReceivedNetMessage
    {
        /** Handle of the GNS Connection that sent said message */
        std::uint32_t gnsConnectionHandle = 0;
        /** The message's sent data as bytes */
        std::vector<std::byte> bytes;
        /** GNS User data for the associated GNS connection at the moment of reading.
         * Clients dont read this field so it is always -1 */
        std::int64_t userData = -1;
    };
    
    /** The first Byte of every Net Message. We use this to identify what kind of message we are receiving, as until
     * now we just know it is a bunch of bytes
     */
    enum class NetMessageType : std::uint8_t
    {
        RequestConnection = 1,
        Welcome = 2,
        PlayerJoined = 3,
        PlayerLeft = 4,
    };

    /** Protocol Version used to identify the layout of the messages, if the messages change their structure with any
     * updates, this version goes up, so a mismatch makes the server reject the client that sent it
     */
    inline constexpr std::uint16_t kProtocolVersion = 1;

    /** Client to Server - Initial messaging request from the client to the server, sending the protocol version
     * to check if the versions match */
    struct RequestConnectionNetMessage
    {
        /** The client's kProtocolVersion */
        std::uint16_t protocolVersion = 0;
    };

    /** Server to Client - Message confirming that the connection was accepted */
    struct WelcomeNetMessage
    {
        /** Entity data of the player entity inside the server */
        ServerEntity player;
    };

    /** Server to Client - Message Notifying that a new client has joined the server */
    struct PlayerJoinedNetMessage
    {
        /** Entity data of the player entity inside the server */
        ServerEntity player;
    };

    /** Server to Client -  Message Notifying that a client has left the server */
    struct PlayerLeftNetMessage
    {
        /** Entity data of the player entity inside the server */
        ServerEntity player;
    };

    /**
     * Takes a peek at the first byte of an incoming NetMessage to try to identify its message type
     * @param bytes Data of the message to read
     * @return The NetMessageType if it was identified.
     */
    std::optional<NetMessageType> PeekMessageType(std::span<const std::byte> bytes);

    /** Serializes a RequestConnectionNetMessage into a vector of bytes
     * @param message the RequestConnectionNetMessage to serialize
     * @return the encoded message bytes
     */
    std::vector<std::byte> WriteNetMessage(const RequestConnectionNetMessage& message);
    
    /** Serializes a WelcomeNetMessage into a vector of bytes
     * @param message the WelcomeNetMessage to serialize
     * @return the encoded message bytes
     */
    std::vector<std::byte> WriteNetMessage(const WelcomeNetMessage& message);
    
    /** Serializes a PlayerJoinedNetMessage into a vector of bytes
     * @param message the PlayerJoinedNetMessage to serialize
     * @return the encoded message bytes
     */
    std::vector<std::byte> WriteNetMessage(const PlayerJoinedNetMessage& message);
    
    /** Serializes a PlayerLeftNetMessage into a vector of bytes
     * @param message the PlayerLeftNetMessage to serialize
     * @return the encoded message bytes
     */
    std::vector<std::byte> WriteNetMessage(const PlayerLeftNetMessage& message);
    
    /**
     * Reads a Connection Request message from a byte sequence.
     * @param bytes the bytes to parse
     * @return the decoded RequestConnectionNetMessage, or no value if the bytes do not contain a valid complete Hello message
     */
    std::optional<RequestConnectionNetMessage> ReadRequestConnectionNetMessage(std::span<const std::byte> bytes);
    /**
     * Reads a Welcome message from its serialized byte representation.
     * @param bytes the bytes to parse
     * @return the decoded Welcome message, or no value when the bytes do not contain a complete and valid Welcome message
     */
    std::optional<WelcomeNetMessage> ReadWelcomeNetMessage(std::span<const std::byte> bytes);
    /**
     * Reads a PlayerJoined message from its serialized byte representation.
     * @param bytes the bytes to parse
     * @return the decoded PlayerJoinedNetMessage, or no value when the bytes do not contain a complete and valid PlayerJoined message
     */
    std::optional<PlayerJoinedNetMessage> ReadPlayerJoinedNetMessage(std::span<const std::byte> bytes);
    /**
     * Reads a PlayerLeft message from its serialized byte representation.
     * @param bytes the bytes to parse
     * @return the decoded PlayerLeftNetMessage, or no value when the bytes do not contain a complete and valid PlayerLeft message
     */
    std::optional<PlayerLeftNetMessage> ReadPlayerLeftNetMessage(std::span<const std::byte> bytes);

    /**
     * Reads a Net Message and calls its corresponding Read Function
     * @tparam NetMessageT Type of the Net message to read
     * @param bytes the bytes to parse
     * @return the decoded NetMessageType message, or no value when the bytes do not contain a complete and valid message
     */
    template <typename NetMessageT>
    std::optional<NetMessageT> ReadNetMessage(const std::span<const std::byte> bytes)
    {
        if constexpr (std::same_as<NetMessageT, RequestConnectionNetMessage>) {
            return ReadRequestConnectionNetMessage(bytes);
        } 
        else if constexpr (std::same_as<NetMessageT, WelcomeNetMessage>) {
            return ReadWelcomeNetMessage(bytes);
        } 
        else if constexpr (std::same_as<NetMessageT, PlayerJoinedNetMessage>) {
            return ReadPlayerJoinedNetMessage(bytes);
        } 
        else if constexpr (std::same_as<NetMessageT, PlayerLeftNetMessage>) {
            return ReadPlayerLeftNetMessage(bytes);
        } 
        else {
            static_assert(false, "Unsupported NetMessageType passed to ReadNetMessage");
        }
        return std::nullopt;
    }
}
