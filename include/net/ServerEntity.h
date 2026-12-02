#pragma once
#include <cstdint>

namespace NET
{
    /**
     * Entity data of an Entity that lives on the server. Equivalent to the ECS Entity but created as a different struct to ensure that 
     * both entities are not interchangeable on our system, since a "Server Entity" does not exist on the client itself.
     */
    struct ServerEntity
    {
        /** The entity's slot index in the server's World */
        std::uint32_t index;
        /** The entity's version in the server's World */
        std::uint32_t version;
    };
}
