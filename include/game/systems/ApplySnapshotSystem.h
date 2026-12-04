#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * Client Only \n Applies the Server's snapshot onto the local entities
 */
class ApplySnapshotSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit ApplySnapshotSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** The Local entities that are tagged as components from the server */
    Query copies;
    /** A boolean to indicate if we received a snapshot with an unkown kind of entity */
    bool loggedUnknownKind = false;
};


