/*
 * Tests for ByteWriter, ByteReader and the step 3 messages, built as their own program.
 *
 * These files include no GNS header, so this target builds on Win32 as well as x64, and the
 * byte layout is checked on both.
 *
 * One program, one test: it counts its own checks and returns non zero if any of them fail.
 */

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <vector>

#include "net/ByteReader.h"
#include "net/ByteWriter.h"
#include "net/NetMessages.h"

namespace
{
    int checks = 0;
    int failures = 0;

    constexpr const char* Pass = "\x1b[1;32m";
    constexpr const char* Fail = "\x1b[1;91m";
    constexpr const char* Reset = "\x1b[0m";

    /** Prints one named expectation, and remembers whether it held. */
    void Check(const char* what, const bool held)
    {
        ++checks;
        if (!held) ++failures;
        std::cout << (held ? "  pass  " : "  FAIL  ") << what << "\n";
    }

    /** @return the given numbers as bytes, so an expected message reads as a list of hex values */
    std::vector<std::byte> Bytes(const std::initializer_list<int> values)
    {
        std::vector<std::byte> bytes;
        for (const int value : values) bytes.push_back(static_cast<std::byte>(value));
        return bytes;
    }
}

int main()
{
    std::cout << "MessageTests\n\n";

    std::cout << "TEST CASE: the writer puts the high byte first, and the reader reads it back\n";
    {
        NET::ByteWriter writer;
        writer.WriteU8(0xAB);
        writer.WriteU16(0x1234);
        writer.WriteU32(0xDEADBEEF);
        const std::vector<std::byte> written(writer.GetBytes().begin(), writer.GetBytes().end());
        Check("the bytes are AB 12 34 DE AD BE EF", written == Bytes({0xAB, 0x12, 0x34, 0xDE, 0xAD, 0xBE, 0xEF}));

        const std::vector<std::byte> taken = writer.TakeBytes();
        Check("TakeBytes hands back all seven bytes", taken.size() == 7);

        NET::ByteReader reader(taken);
        const std::uint8_t u8 = reader.ReadU8();
        const std::uint16_t u16 = reader.ReadU16();
        const std::uint32_t u32 = reader.ReadU32();
        Check("the reader returns the same three numbers", u8 == 0xAB && u16 == 0x1234 && u32 == 0xDEADBEEF);
        Check("the reader is valid and at the end", reader.IsValid() && reader.AtEnd());
    }

    std::cout << "\nTEST CASE: zero and the largest values round-trip\n";
    {
        NET::ByteWriter writer;
        writer.WriteU16(std::numeric_limits<std::uint16_t>::max());
        writer.WriteU32(std::numeric_limits<std::uint32_t>::max());
        writer.WriteU32(0);
        NET::ByteReader reader(writer.GetBytes());
        const std::uint16_t max16 = reader.ReadU16();
        const std::uint32_t max32 = reader.ReadU32();
        const std::uint32_t zero = reader.ReadU32();
        Check("FFFF, FFFFFFFF and 0 come back", max16 == 0xFFFF && max32 == 0xFFFFFFFFu && zero == 0);
        Check("the reader is valid and at the end", reader.IsValid() && reader.AtEnd());
    }

    std::cout << "\nTEST CASE: a read past the end returns 0, and the failure sticks\n";
    {
        const std::vector<std::byte> one = Bytes({7});
        NET::ByteReader reader(one);
        reader.ReadU8();
        Check("a second U8 from one byte returns 0", reader.ReadU8() == 0);
        Check("the reader is now invalid", !reader.IsValid());

        const std::vector<std::byte> three = Bytes({1, 2, 3});
        NET::ByteReader shortReader(three);
        Check("a U32 from three bytes returns 0, not half a number", shortReader.ReadU32() == 0);
        Check("a later U8 fails too, though a byte is left", shortReader.ReadU8() == 0 && !shortReader.IsValid());
    }

    std::cout << "\nTEST CASE: each message has the exact bytes the plan sets\n";
    {
        Check("RequestConnection { 1 } is 01 00 01", NET::WriteNetMessage(NET::RequestConnectionNetMessage{NET::kProtocolVersion}) == Bytes({1, 0, 1}));
        Check("Welcome { index 0x01020304, version 5 } is 02 00 00 00 05 01 02 03 04, version first as in ToBits",
              NET::WriteNetMessage(NET::WelcomeNetMessage{{0x01020304, 5}}) == Bytes({2, 0, 0, 0, 5, 1, 2, 3, 4}));
        Check("PlayerJoined { index 7, version 9 } is 03 00 00 00 09 00 00 00 07",
              NET::WriteNetMessage(NET::PlayerJoinedNetMessage{{7, 9}}) == Bytes({3, 0, 0, 0, 9, 0, 0, 0, 7}));
        Check("PlayerLeft { FFFFFFFF, FFFFFFFF } is 04 and eight FF",
              NET::WriteNetMessage(NET::PlayerLeftNetMessage{{0xFFFFFFFFu, 0xFFFFFFFFu}}) ==
              Bytes({4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}));
        Check("Input { tick 0x01020304, actions 0b1001'0001 } is 05 01 02 03 04 91, six bytes",
              NET::WriteNetMessage(NET::InputNetMessage{0x01020304, 0b1001'0001}) == Bytes({5, 1, 2, 3, 4, 0x91}));
    }

    std::cout << "\nTEST CASE: each message round-trips\n";
    {
        const auto hello = NET::ReadRequestConnectionNetMessage(NET::WriteNetMessage(NET::RequestConnectionNetMessage{0xBEEF}));
        Check("RequestConnection", hello && hello->protocolVersion == 0xBEEF);
        const auto welcome = NET::ReadWelcomeNetMessage(NET::WriteNetMessage(NET::WelcomeNetMessage{{123456789, 987654321}}));
        Check("Welcome, with index and version in order",
              welcome && welcome->player.index == 123456789 && welcome->player.version == 987654321);
        const auto joined = NET::ReadPlayerJoinedNetMessage(NET::WriteNetMessage(NET::PlayerJoinedNetMessage{{42, 1}}));
        Check("PlayerJoined", joined && joined->player.index == 42 && joined->player.version == 1);
        const auto left = NET::ReadPlayerLeftNetMessage(NET::WriteNetMessage(NET::PlayerLeftNetMessage{{43, 2}}));
        Check("PlayerLeft", left && left->player.index == 43 && left->player.version == 2);
        const auto input = NET::ReadInputNetMessage(NET::WriteNetMessage(NET::InputNetMessage{0xFFFFFFFEu, 0xFF}));
        Check("Input, with a tick near the wrap and every action bit", input && input->tick == 0xFFFFFFFEu && input->heldActions == 0xFF);
        const auto viaTemplate = NET::ReadNetMessage<NET::InputNetMessage>(NET::WriteNetMessage(NET::InputNetMessage{7, 0b0000'1001}));
        Check("Input through ReadNetMessage<InputNetMessage>", viaTemplate && viaTemplate->tick == 7 && viaTemplate->heldActions == 0b0000'1001);
    }

    std::cout << "\nTEST CASE: a bad message reads as no value\n";
    {
        const std::vector<std::byte> welcome = NET::WriteNetMessage(NET::WelcomeNetMessage{{1, 2}});
        bool everyCutFails = true;
        for (std::size_t size = 0; size < welcome.size(); ++size)
        {
            const std::vector<std::byte> cut(welcome.begin(), welcome.begin() + static_cast<std::ptrdiff_t>(size));
            if (NET::ReadWelcomeNetMessage(cut)) everyCutFails = false;
        }
        Check("every cut-short Welcome, 0 to 8 bytes", everyCutFails);

        std::vector<std::byte> extra = welcome;
        extra.push_back(std::byte{0});
        Check("a Welcome with one extra byte", !NET::ReadWelcomeNetMessage(extra));
        Check("Welcome bytes read as a RequestConnection", !NET::ReadRequestConnectionNetMessage(welcome));
        Check("PlayerLeft bytes read as a PlayerJoined", !NET::ReadPlayerJoinedNetMessage(NET::WriteNetMessage(NET::PlayerLeftNetMessage{{9, 1}})));
        Check("an empty message read as a RequestConnection", !NET::ReadRequestConnectionNetMessage({}));

        const std::vector<std::byte> input = NET::WriteNetMessage(NET::InputNetMessage{1, 1});
        const std::vector<std::byte> fiveBytes(input.begin(), input.end() - 1);
        Check("an Input cut to 5 bytes", !NET::ReadInputNetMessage(fiveBytes));
        std::vector<std::byte> sevenBytes = input;
        sevenBytes.push_back(std::byte{0});
        Check("an Input with a 7th byte", !NET::ReadInputNetMessage(sevenBytes));
        Check("Input bytes read as a RequestConnection", !NET::ReadRequestConnectionNetMessage(input));
    }

    std::cout << "\nTEST CASE: WriteF32 and ReadF32 round-trip bit-exact, high byte first\n";
    {
        const std::array<float, 4> values = {0.0f, -0.0f, 1.5f, -1e30f};
        NET::ByteWriter writer;
        for (const float value : values) writer.WriteF32(value);
        Check("four floats are 16 bytes", writer.GetBytes().size() == 16);
        const std::vector<std::byte> written(writer.GetBytes().begin(), writer.GetBytes().end());
        /* 1.5f is 0x3FC00000, so its first byte on the wire is 3F */
        Check("1.5 is written 3F C0 00 00", std::vector<std::byte>(written.begin() + 8, written.begin() + 12) ==
              Bytes({0x3F, 0xC0, 0x00, 0x00}));
        NET::ByteReader reader(writer.GetBytes());
        bool bitExact = true;
        for (const float value : values)
        {
            /* Compared as bits, because 0.0f == -0.0f would hide a lost sign */
            bitExact = bitExact && std::bit_cast<std::uint32_t>(reader.ReadF32()) == std::bit_cast<std::uint32_t>(value);
        }
        Check("0, -0, 1.5 and -1e30 read back with the same bits", bitExact && reader.IsValid() && reader.AtEnd());
        NET::ByteReader shortReader(Bytes({0x3F, 0xC0, 0x00}));
        Check("a float cut to 3 bytes reads as 0 and marks the reader invalid",
              shortReader.ReadF32() == 0.0f && !shortReader.IsValid());
    }

    std::cout << "\nTEST CASE: a snapshot has the exact bytes the plan sets\n";
    {
        const NET::SnapshotNetMessage empty{.tick = 0x01020304, .entries = {}};
        Check("a snapshot with 0 entries is 06, the tick, then a count of 0: 7 bytes",
              NET::WriteNetMessage(empty) == Bytes({6, 1, 2, 3, 4, 0, 0}));

        const NET::SnapshotNetMessage two{
            .tick = 9,
            .entries = {
                {.serverEntity = {.index = 0x0A, .version = 0x0B}, .kind = 2,
                 .position = {1.5f, 0.0f, -0.0f}, .orientation = {0.0f, 0.0f, 0.0f, 1.0f}},
                {.serverEntity = {.index = 7, .version = 1}, .kind = 0,
                 .position = {-3.0f, 1.0f, 5.0f}, .orientation = {0.5f, 0.5f, 0.5f, 0.5f}}
            }
        };
        const std::vector<std::byte> bytes = NET::WriteNetMessage(two);
        Check("a snapshot with 2 entries is 7 + 2 x 37 = 81 bytes", bytes.size() == 81);
        const std::vector<std::byte> expectedStart = Bytes({
            6, 0, 0, 0, 9, 0, 2,
            0, 0, 0, 0x0B, 0, 0, 0, 0x0A,
            2,
            0x3F, 0xC0, 0, 0, 0, 0, 0, 0, 0x80, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x3F, 0x80, 0, 0
        });
        Check("the header, then the first entry: version, index, kind, position x y z, orientation x y z w",
              bytes.size() >= expectedStart.size() &&
              std::vector<std::byte>(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(expectedStart.size())) ==
              expectedStart);

        const auto read = NET::ReadSnapshotNetMessage(bytes);
        bool same = read && read->tick == 9 && read->entries.size() == 2;
        for (std::size_t i = 0; same && i < 2; ++i)
        {
            const NET::SnapshotEntry& a = read->entries[i];
            const NET::SnapshotEntry& b = two.entries[i];
            same = a.serverEntity.index == b.serverEntity.index && a.serverEntity.version == b.serverEntity.version &&
                a.kind == b.kind && a.position == b.position && a.orientation == b.orientation;
        }
        Check("the 2-entry snapshot reads back equal", same);
        const auto readEmpty = NET::ReadSnapshotNetMessage(NET::WriteNetMessage(empty));
        Check("the 0-entry snapshot reads back with its tick and no entries",
              readEmpty && readEmpty->tick == 0x01020304 && readEmpty->entries.empty());
        const auto viaTemplate = NET::ReadNetMessage<NET::SnapshotNetMessage>(bytes);
        Check("a snapshot reads through ReadNetMessage<SnapshotNetMessage>", viaTemplate && viaTemplate->entries.size() == 2);
    }

    std::cout << "\nTEST CASE: a bad snapshot reads as no value\n";
    {
        const NET::SnapshotNetMessage two{.tick = 1, .entries = {{}, {}}};
        const std::vector<std::byte> bytes = NET::WriteNetMessage(two);
        Check("a snapshot cut short by a byte", !NET::ReadSnapshotNetMessage(std::vector<std::byte>(bytes.begin(), bytes.end() - 1)));
        std::vector<std::byte> extra = bytes;
        extra.push_back(std::byte{0});
        Check("a snapshot with one extra byte", !NET::ReadSnapshotNetMessage(extra));
        std::vector<std::byte> countTooBig = bytes;
        countTooBig[6] = std::byte{3};
        Check("a count of 3 over 2 entries' bytes", !NET::ReadSnapshotNetMessage(countTooBig));
        std::vector<std::byte> countTooSmall = bytes;
        countTooSmall[6] = std::byte{1};
        Check("a count of 1 over 2 entries' bytes", !NET::ReadSnapshotNetMessage(countTooSmall));
        Check("a count of 65,535 in a 7-byte message", !NET::ReadSnapshotNetMessage(Bytes({6, 0, 0, 0, 1, 0xFF, 0xFF})));
        Check("a snapshot cut inside its header", !NET::ReadSnapshotNetMessage(Bytes({6, 0, 0, 0, 1, 0})));
        Check("snapshot bytes read as an Input", !NET::ReadInputNetMessage(bytes));
        Check("Input bytes read as a snapshot", !NET::ReadSnapshotNetMessage(NET::WriteNetMessage(NET::InputNetMessage{1, 1})));
    }

    std::cout << "\nTEST CASE: PeekMessageType knows types 1 to 6 and nothing else\n";
    {
        Check("an empty message has no type", !NET::PeekMessageType({}));
        Check("type 0 is refused, so a zeroed message is never valid", !NET::PeekMessageType(Bytes({0})));
        Check("type 7 is refused", !NET::PeekMessageType(Bytes({7})));
        Check("type 255 is refused", !NET::PeekMessageType(Bytes({255})));
        bool allKnown = true;
        for (int type = 1; type <= 6; ++type)
        {
            const auto peeked = NET::PeekMessageType(Bytes({type}));
            allKnown = allKnown && peeked && static_cast<int>(*peeked) == type;
        }
        Check("types 1 to 6 are known", allKnown);
        const auto peekedSnapshot = NET::PeekMessageType(NET::WriteNetMessage(NET::SnapshotNetMessage{.tick = 1, .entries = {}}));
        Check("a written snapshot peeks as Snapshot", peekedSnapshot && *peekedSnapshot == NET::NetMessageType::Snapshot);
        const auto peeked = NET::PeekMessageType(NET::WriteNetMessage(NET::WelcomeNetMessage{{1, 2}}));
        Check("a written Welcome peeks as Welcome", peeked && *peeked == NET::NetMessageType::Welcome);
        const auto peekedInput = NET::PeekMessageType(NET::WriteNetMessage(NET::InputNetMessage{1, 0}));
        Check("a written Input peeks as Input, so the sorter will not drop it", peekedInput && *peekedInput == NET::NetMessageType::Input);
    }

    std::cout << "\n" << (failures == 0 ? Pass : Fail) << checks - failures << " of " << checks
        << " checks passed" << Reset << "\n";
    return failures == 0 ? 0 : 1;
}
