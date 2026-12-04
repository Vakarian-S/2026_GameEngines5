#include "net/NetMessages.h"

#include <cassert>

#include "net/ByteReader.h"
#include "net/ByteWriter.h"

namespace
{
    /**
     * Creates a Byte writer, initializing it with the specified message type.
     * @param type the message type to write as the first byte
     * @return a byte writer initialized with the encoded message type
     */
    NET::ByteWriter Begin(const NET::NetMessageType type)
    {
        NET::ByteWriter writer;
        writer.WriteU8(static_cast<std::uint8_t>(type));
        return writer;
    }

    /**
     * Checks the first byte of the given Byte reader to read its message type, and compares it to the one passed to check
     * if the message is of the expected type
     * @param byteReader the byte reader to read the message type from
     * @param netMessageType the expected message type to compare against
     * @return true if the next byte matches the expected type
     */
    bool IsExpectedNetMessageType(NET::ByteReader& byteReader, const NET::NetMessageType netMessageType)
    {
        return byteReader.ReadU8() == static_cast<std::uint8_t>(netMessageType) && byteReader.IsValid();
    }

    /**
     * Finishes decoding a message by verifying that the reader remained valid and consumed all bytes.
     * @tparam T MessageType of the message to read
     * @param reader the byte reader used to decode the message
     * @param netMessage the decoded net message as a value to move into the return when decoding completed successfully
     * @return the decoded message, or no value if the reader is invalid or has unread bytes remaining
     */
    template <typename T>
    std::optional<T> FinishReadingNetMessage(const NET::ByteReader& reader, T netMessage)
    {
        if (!reader.IsValid() || !reader.AtEnd()) return std::nullopt;
        return std::move(netMessage);
    }

    /** Writes a server entity as two U32s, version first. */
    void WriteServerEntity(NET::ByteWriter& writer, const NET::ServerEntity entity)
    {
        writer.WriteU32(entity.version);
        writer.WriteU32(entity.index);
    }

    /** Reads a server entity that WriteServerEntity wrote. The reader turns invalid when bytes are missing */
    NET::ServerEntity ReadServerEntity(NET::ByteReader& reader)
    {
        /* The version comes first on the wire, so read it before the index */
        const std::uint32_t version = reader.ReadU32();
        const std::uint32_t index = reader.ReadU32();
        return NET::ServerEntity{.index = index, .version = version};
    }

    /** Bytes before the first snapshot entry: the type, the tick, and the entry count */
    constexpr std::size_t kSnapshotHeaderBytes = 7;
    /** Bytes in one snapshot entry: the server entity, the kind, the position and the orientation */
    constexpr std::size_t kSnapshotEntryBytes = 37;
}

std::optional<NET::NetMessageType> NET::PeekMessageType(const std::span<const std::byte> bytes)
{
    if (bytes.empty()) return std::nullopt;
    const auto value = std::to_integer<std::uint8_t>(bytes[0]);
    if (value < static_cast<std::uint8_t>(NetMessageType::RequestConnection) || value > static_cast<std::uint8_t>(
        NetMessageType::Snapshot))
        return std::nullopt;
    return static_cast<NetMessageType>(value);
}

std::vector<std::byte> NET::WriteNetMessage(const RequestConnectionNetMessage& message)
{
    ByteWriter writer = Begin(NetMessageType::RequestConnection);
    writer.WriteU16(message.protocolVersion);
    return writer.TakeBytes();
}

std::vector<std::byte> NET::WriteNetMessage(const WelcomeNetMessage& message)
{
    ByteWriter writer = Begin(NetMessageType::Welcome);
    WriteServerEntity(writer, message.player);
    return writer.TakeBytes();
}

std::vector<std::byte> NET::WriteNetMessage(const PlayerJoinedNetMessage& message)
{
    ByteWriter writer = Begin(NetMessageType::PlayerJoined);
    WriteServerEntity(writer, message.player);
    return writer.TakeBytes();
}

std::vector<std::byte> NET::WriteNetMessage(const PlayerLeftNetMessage& message)
{
    ByteWriter writer = Begin(NetMessageType::PlayerLeft);
    WriteServerEntity(writer, message.player);
    return writer.TakeBytes();
}

std::vector<std::byte> NET::WriteNetMessage(const InputNetMessage& message)
{
    ByteWriter writer = Begin(NetMessageType::Input);
    writer.WriteU32(message.tick);
    writer.WriteU8(message.heldActions);
    return writer.TakeBytes();
}

std::vector<std::byte> NET::WriteNetMessage(const SnapshotNetMessage& message)
{
    ByteWriter writer = Begin(NetMessageType::Snapshot);
    writer.WriteU32(message.tick);
    assert(message.entries.size() <= 0xFFFF);
    const std::uint16_t count = static_cast<std::uint16_t>(message.entries.size());
    writer.WriteU16(count);
    for (const auto& [serverEntity, kind, position, orientation] : message.entries)
    {
        WriteServerEntity(writer, serverEntity);
        writer.WriteU8(kind);
        writer.WriteF32(position[0]);
        writer.WriteF32(position[1]);
        writer.WriteF32(position[2]);
        writer.WriteF32(orientation[0]);
        writer.WriteF32(orientation[1]);
        writer.WriteF32(orientation[2]);
        writer.WriteF32(orientation[3]);
    }
    return writer.TakeBytes();
}

std::optional<NET::RequestConnectionNetMessage> NET::ReadRequestConnectionNetMessage(
    const std::span<const std::byte> bytes)
{
    ByteReader reader(bytes);
    if (!IsExpectedNetMessageType(reader, NetMessageType::RequestConnection)) return std::nullopt;
    const RequestConnectionNetMessage message{.protocolVersion = reader.ReadU16()};
    return FinishReadingNetMessage(reader, message);
}

std::optional<NET::WelcomeNetMessage> NET::ReadWelcomeNetMessage(const std::span<const std::byte> bytes)
{
    ByteReader reader(bytes);
    if (!IsExpectedNetMessageType(reader, NetMessageType::Welcome)) return std::nullopt;
    const WelcomeNetMessage message{.player = ReadServerEntity(reader)};
    return FinishReadingNetMessage(reader, message);
}

std::optional<NET::PlayerJoinedNetMessage> NET::ReadPlayerJoinedNetMessage(const std::span<const std::byte> bytes)
{
    ByteReader reader(bytes);
    if (!IsExpectedNetMessageType(reader, NetMessageType::PlayerJoined)) return std::nullopt;
    const PlayerJoinedNetMessage message{.player = ReadServerEntity(reader)};
    return FinishReadingNetMessage(reader, message);
}

std::optional<NET::PlayerLeftNetMessage> NET::ReadPlayerLeftNetMessage(const std::span<const std::byte> bytes)
{
    ByteReader reader(bytes);
    if (!IsExpectedNetMessageType(reader, NetMessageType::PlayerLeft)) return std::nullopt;
    const PlayerLeftNetMessage message{.player = ReadServerEntity(reader)};
    return FinishReadingNetMessage(reader, message);
}

std::optional<NET::InputNetMessage> NET::ReadInputNetMessage(const std::span<const std::byte> bytes)
{
    ByteReader reader(bytes);
    if (!IsExpectedNetMessageType(reader, NetMessageType::Input)) return std::nullopt;
    const InputNetMessage message{.tick = reader.ReadU32(), .heldActions = reader.ReadU8()};
    return FinishReadingNetMessage(reader, message);
}

std::optional<NET::SnapshotNetMessage> NET::ReadSnapshotNetMessage(const std::span<const std::byte> bytes)
{
    ByteReader reader(bytes);
    if (!IsExpectedNetMessageType(reader, NetMessageType::Snapshot)) return std::nullopt;
    const std::uint32_t tick = reader.ReadU32();
    const std::uint16_t count = reader.ReadU16();
    /* Checked before the reserve, so a count bigger than the bytes allocates nothing */
    if (bytes.size() != kSnapshotHeaderBytes + count * kSnapshotEntryBytes) return std::nullopt;

    std::vector<SnapshotEntry> entries;
    entries.reserve(count);
    for (std::uint16_t i = 0; i < count; ++i)
    {
        const ServerEntity serverEntity = ReadServerEntity(reader);
        const std::uint8_t kind = reader.ReadU8();
        const std::array<float, 3> position = {reader.ReadF32(), reader.ReadF32(), reader.ReadF32()};
        const std::array<float, 4> orientation = {
            reader.ReadF32(), reader.ReadF32(), reader.ReadF32(), reader.ReadF32()
        };
        entries.push_back({serverEntity, kind, position, orientation});
    }
    return FinishReadingNetMessage(reader, SnapshotNetMessage{.tick = tick, .entries = std::move(entries)});
}
