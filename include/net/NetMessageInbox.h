#pragma once
#include <cstdint>
#include <vector>

namespace NET
{
    /**
     * An inbox that stores a queue of Net Messages as they arrive. It is meant to be read and cleared per tick.
     * @tparam NetMessageT Type of the NetMessage that this inbox contains.
     * @remarks @c DOCS::Resource @c DOCS::Netcode
     */
    template <typename NetMessageT>
    struct NetMessageInbox
    {
        /** An entry for the inbox, it contains the NetMessage itself, the client's connection handle and it's user data */
        struct InboxEntry
        {
            /** The GNS user data for the connection handle of this entry. In our system the user data is the server's connection entity data */
            std::int64_t userData;
            /** Handle of the GNS Connection that sent said message */
            std::uint32_t gnsConnectionHandle;
            /** Decoded NetMessage of the given type */
            NetMessageT message;
        };
        /** Queue of entries for this inbox, each one contains the message and sender's data */
        std::vector<InboxEntry> entries;
    };
}
