#pragma once
#include "net/ServerEntity.h"

namespace NET
{
    /**
     * Client only \n Stores a reference to the player entity on the server
     * @remarks @c DOCS::Resource @c DOCS::Netcode
     */
    struct LocalPlayerServerEntity
    {
        /** The server entity data for the remote player entity */
        ServerEntity serverEntity;
    };
}
