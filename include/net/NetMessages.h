#pragma once

#include <array>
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

    /** Types of Send mode for each Net Message */
    enum class NetSendMode : std::uint8_t
    {
        /** Reliable Messages arrive once and in order */
        Reliable,
        /** Unreliable messages might get dropped, reordered, or duplicated */
        Unreliable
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
        Input = 5,
        Snapshot = 6
    };

    /** Protocol Version used to identify the layout of the messages, if the messages change their structure with any
     * updates, this version goes up, so a mismatch makes the server reject the client that sent it
     */
    inline constexpr std::uint16_t kProtocolVersion = 1;

    /** Client to Server \n Initial messaging request from the client to the server, sending the protocol version
     * to check if the versions match */
    struct RequestConnectionNetMessage
    {
        /** The client's kProtocolVersion */
        std::uint16_t protocolVersion = 0;
    };

    /** Server to Client \n Message confirming that the connection was accepted */
    struct WelcomeNetMessage
    {
        /** Entity data of the player entity inside the server */
        ServerEntity player;
    };

    /** Server to Client \n Message Notifying that a new client has joined the server */
    struct PlayerJoinedNetMessage
    {
        /** Entity data of the player entity inside the server */
        ServerEntity player;
    };

    /** Server to Client \n Message Notifying that a client has left the server */
    struct PlayerLeftNetMessage
    {
        /** Entity data of the player entity inside the server */
        ServerEntity player;
    };

    /** Move up the screen, W by default */
    inline constexpr std::uint8_t kInputMoveUp = 1 << 0;
    /** Move down the screen, S by default */
    inline constexpr std::uint8_t kInputMoveDown = 1 << 1;
    /** Move left the screen, A by default */
    inline constexpr std::uint8_t kInputMoveLeft = 1 << 2;
    /** Move right the screen, D by default */
    inline constexpr std::uint8_t kInputMoveRight = 1 << 3;
    /** Shoot Up, Up Arrow Key by default */
    inline constexpr std::uint8_t kInputAimUp = 1 << 4;
    /** Shoot Down, Down Arrow Key by default */
    inline constexpr std::uint8_t kInputAimDown = 1 << 5;
    /** Shoot Left, Left Arrow Key by default */
    inline constexpr std::uint8_t kInputAimLeft = 1 << 6;
    /** Shoot Right, Right Arrow Key by default */
    inline constexpr std::uint8_t kInputAimRight = 1 << 7;

    /**
     * Client to Server \n Message notifying the server the client performed a certain input
     */
    struct InputNetMessage
    {
        /** The client's FixedTickCount when it sent this input: the client's clock, not the server's */
        std::uint32_t tick = 0;
        /** 8 Bit int where every bit maps to an action */
        std::uint8_t heldActions = 0;
    };

    /** An entry of a server snapshot, it represents one entity */
    struct SnapshotEntry
    {
        /** Entity index data for the entity on the server */
        ServerEntity serverEntity;
        /** What kind of entity is this one */
        std::uint8_t kind;
        /** Vec 3 of the position */
        std::array<float, 3> position;
        /** Quaternion of the entity */
        std::array<float, 4> orientation;
    };

    /** Server to Client \n Sends a snapshot of the current state of the game, one per each entity */
    struct SnapshotNetMessage
    {
        /** The server's FixedTickCount when it built this snapshot: the server's clock, not the client's */
        std::uint32_t tick;
        /** The entries of this Snapshot, one per entity */
        std::vector<SnapshotEntry> entries;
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

    /** Serializes a InputNetMessage into a vector of bytes
     * @param message the InputNetMessage to serialize
     * @return the encoded message bytes
     */
    std::vector<std::byte> WriteNetMessage(const InputNetMessage& message);

    /** Serializes a SnapshotNetMessage into a vector of bytes
     * @param message the SnapshotNetMessage to serialize
     * @return the encoded message bytes
     */
    std::vector<std::byte> WriteNetMessage(const SnapshotNetMessage& message);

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
     * Reads a InputNetMessage from its serialized byte representation.
     * @param bytes the bytes to parse
     * @return the decoded InputNetMessage, or no value when the bytes do not contain a complete and valid InputNetMessage
     */
    std::optional<InputNetMessage> ReadInputNetMessage(std::span<const std::byte> bytes);
    /**
     * Reads a SnapshotNetMessage from its serialized byte representation.
     * @param bytes the bytes to parse
     * @return the decoded SnapshotNetMessage, or no value when the bytes do not contain a complete and valid SnapshotNetMessage
     */
    std::optional<SnapshotNetMessage> ReadSnapshotNetMessage(std::span<const std::byte> bytes);

    /**
     * Reads a Net Message and calls its corresponding Read Function
     * @tparam NetMessageT Type of the Net message to read
     * @param bytes the bytes to parse
     * @return the decoded NetMessageType message, or no value when the bytes do not contain a complete and valid message
     */
    template <typename NetMessageT>
    std::optional<NetMessageT> ReadNetMessage(const std::span<const std::byte> bytes)
    {
        if constexpr (std::same_as<NetMessageT, RequestConnectionNetMessage>)
        {
            return ReadRequestConnectionNetMessage(bytes);
        }
        else if constexpr (std::same_as<NetMessageT, WelcomeNetMessage>)
        {
            return ReadWelcomeNetMessage(bytes);
        }
        else if constexpr (std::same_as<NetMessageT, PlayerJoinedNetMessage>)
        {
            return ReadPlayerJoinedNetMessage(bytes);
        }
        else if constexpr (std::same_as<NetMessageT, PlayerLeftNetMessage>)
        {
            return ReadPlayerLeftNetMessage(bytes);
        }
        else if constexpr (std::same_as<NetMessageT, InputNetMessage>)
        {
            return ReadInputNetMessage(bytes);
        }
        else if constexpr (std::same_as<NetMessageT, SnapshotNetMessage>)
        {
            return ReadSnapshotNetMessage(bytes);
        }
        else
        {
            static_assert(false, "Unsupported NetMessageType passed to ReadNetMessage");
        }
        return std::nullopt;
    }
}
