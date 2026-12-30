/*
 * Tests for how a character faces and walks: ChooseFacingSystem, RotateCharactersSystem and MovePlayersSystem, run
 * together in the order the tutorial island adds them. Built as their own program.
 *
 * They use the ECS and the math library but no SDL, so this target builds on Win32 as well as x64.
 *
 * One program, one test: it counts its own checks and returns non zero if any of them fail.
 */

#include <cmath>
#include <iostream>
#include <memory>

#include "ConstantsConversions.h"
#include "QMath.h"
#include "VMath.h"
#include "Vector.h"
#include "core/Components.h"
#include "ecs/Entity.h"
#include "ecs/Phase.h"
#include "ecs/SystemRegistry.h"
#include "ecs/World.h"
#include "game/Components.h"
#include "game/systems/ChooseFacingSystem.h"
#include "game/systems/MovePlayersSystem.h"
#include "game/systems/RotateCharactersSystem.h"
#include "physics/Components.h"

namespace
{
    int checks = 0;
    int failures = 0;

    constexpr const char* Pass = "\x1b[1;32m";
    constexpr const char* Fail = "\x1b[1;91m";
    constexpr const char* Reset = "\x1b[0m";

    constexpr float kStep = 1.0f / 60.0f;
    constexpr float kSpeed = 6.0f;
    constexpr float kBackwardSpeed = 4.5f;
    /** Long enough for any turn to end */
    constexpr int kFullTurnSteps = 60;
    const MATH::Vec3 kNone(0.0f, 0.0f, 0.0f);

    /** Prints one named expectation, and remembers whether it held. */
    void Check(const char* what, const bool held)
    {
        ++checks;
        if (!held) ++failures;
        std::cout << (held ? "  pass  " : "  FAIL  ") << what << "\n";
    }

    bool Near(const float a, const float b, const float tolerance = 0.01f) { return std::abs(a - b) <= tolerance; }

    /** @return the direction at an angle on the ground. 0 is +Z and 90 is +X */
    MATH::Vec3 At(const float degrees)
    {
        const float radians = degrees * MATH::kDegreesToRadians;
        return MATH::Vec3(std::sin(radians), 0.0f, std::cos(radians));
    }

    /** A World with the three systems, in the order the tutorial island adds them */
    struct Island
    {
        World world;
        SystemRegistry systems;

        Island() : systems(world)
        {
            systems.Add(Phase::Fixed, std::make_unique<ChooseFacingSystem>(world));
            systems.Add(Phase::Fixed, std::make_unique<RotateCharactersSystem>(world));
            systems.Add(Phase::Fixed, std::make_unique<MovePlayersSystem>(world, kSpeed));
        }

        Entity SpawnCharacter()
        {
            return world.CreateEntity(TransformComponent{}, PHYSICS::VelocityComponent{}, FacingComponent{},
                                      PlayerCommandComponent{});
        }

        /** Gives a command and runs some fixed steps with it */
        void Hold(const Entity entity, const MATH::Vec3& move, const MATH::Vec3& aim, const int steps = 1)
        {
            *world.GetComponent<PlayerCommandComponent>(entity) = {.moveDirection = move, .aimDirection = aim};
            Run(steps);
        }

        void Run(const int steps)
        {
            for (int i = 0; i < steps; ++i) systems.RunPhase(Phase::Fixed, kStep);
        }

        /** @return the degrees between the front of the entity and a direction, from 0 to 180 */
        float DegreesFrom(const Entity entity, const MATH::Vec3& direction)
        {
            const MATH::Vec3 front = MATH::QMath::rotate(MATH::Vec3(0.0f, 0.0f, 1.0f),
                                                         world.GetComponent<TransformComponent>(entity)->orientation);
            const float cross = front.z * direction.x - front.x * direction.z;
            const float dot = front.x * direction.x + front.z * direction.z;
            return std::abs(std::atan2(cross, dot)) * MATH::kRadiansToDegrees;
        }

        bool Faces(const Entity entity, const float degrees) { return DegreesFrom(entity, At(degrees)) < 0.1f; }

        bool IsBackward(const Entity entity)
        {
            return world.GetComponent<FacingComponent>(entity)->isWalkingBackwards;
        }

        float Speed(const Entity entity)
        {
            return MATH::VMath::mag(world.GetComponent<PHYSICS::VelocityComponent>(entity)->metresPerSecond);
        }
    };
}

int main()
{
    std::cout << "\n===== Which way a character faces =====\n";
    {
        Island island;
        const Entity player = island.SpawnCharacter();
        island.Run(kFullTurnSteps);
        Check("with no input since the spawn, it looks along +Z", island.Faces(player, 0.0f));
        island.Hold(player, At(90.0f), kNone, kFullTurnSteps);
        Check("with no aim, it faces where it walks", island.Faces(player, 90.0f));
        island.Hold(player, kNone, kNone, kFullTurnSteps);
        Check("it keeps its facing after the player lets go", island.Faces(player, 90.0f));
        island.Hold(player, At(90.0f), At(180.0f), kFullTurnSteps);
        Check("the aim wins over the walk", island.Faces(player, 180.0f));
        island.Hold(player, kNone, At(-45.0f), kFullTurnSteps);
        Check("it turns to the aim while it stands", island.Faces(player, -45.0f));
    }
    {
        Island island;
        const Entity player = island.SpawnCharacter();
        island.Hold(player, At(90.0f), kNone);
        island.Hold(player, kNone, kNone, kFullTurnSteps);
        Check("a tap of one step still finishes the turn", island.Faces(player, 90.0f));
    }

    std::cout << "\n===== How it turns =====\n";
    {
        Island island;
        const Entity player = island.SpawnCharacter();
        island.Hold(player, kNone, At(90.0f), 12);
        /* At 15 per second, 0.2 s leaves e^-3 of the turn */
        Check("0.2 s closes 95% of a quarter turn",
              Near(island.DegreesFrom(player, At(90.0f)), 90.0f * std::exp(-3.0f), 0.1f));
    }
    {
        Island island;
        const Entity player = island.SpawnCharacter();
        island.Hold(player, kNone, At(170.0f), kFullTurnSteps);
        bool isShortWay = true;
        for (int step = 0; step < kFullTurnSteps; ++step)
        {
            island.Hold(player, kNone, At(-170.0f));
            if (island.DegreesFrom(player, At(180.0f)) > 10.1f) isShortWay = false;
        }
        Check("from 170 to -170 it crosses 180 and never swings through the front", isShortWay);
        Check("and it ends at -170", island.Faces(player, -170.0f));
        island.Hold(player, kNone, At(10.0f), kFullTurnSteps);
        Check("a half turn ends at the opposite side", island.Faces(player, 10.0f));
    }
    {
        Island island;
        const Entity first = island.SpawnCharacter();
        const Entity second = island.SpawnCharacter();
        const Entity third = island.SpawnCharacter();
        island.Hold(first, kNone, At(90.0f), 0);
        island.Hold(second, kNone, At(180.0f), 0);
        island.Hold(third, kNone, At(-90.0f), kFullTurnSteps);
        Check("three characters each turn to their own aim",
              island.Faces(first, 90.0f) && island.Faces(second, 180.0f) && island.Faces(third, -90.0f));
    }
    {
        Island island;
        const Entity turret = island.world.CreateEntity(TransformComponent{},
                                                        FacingComponent{.targetDirection = At(120.0f)});
        island.Run(kFullTurnSteps);
        Check("a turret with no command turns to the direction another system gave it", island.Faces(turret, 120.0f));
    }

    std::cout << "\n===== When it walks backward =====\n";
    for (const float side : {1.0f, -1.0f})
    {
        std::cout << (side > 0.0f ? "  walking off to +X\n" : "  walking off to -X\n");
        Island island;
        const Entity player = island.SpawnCharacter();
        const MATH::Vec3 aim = At(0.0f);
        island.Hold(player, At(0.0f), aim);
        Check("walking toward the aim is forward", !island.IsBackward(player));
        island.Hold(player, At(side * 104.0f), aim);
        Check("from forward, 104 degrees is still forward", !island.IsBackward(player));
        island.Hold(player, At(side * 106.0f), aim);
        Check("106 degrees starts backward", island.IsBackward(player));
        island.Hold(player, At(side * 81.0f), aim);
        Check("from backward, 81 degrees is still backward", island.IsBackward(player));
        island.Hold(player, At(side * 79.0f), aim);
        Check("79 degrees stops it", !island.IsBackward(player));
    }
    {
        Island island;
        const Entity player = island.SpawnCharacter();
        island.Hold(player, At(180.0f), At(0.0f));
        island.Hold(player, kNone, At(0.0f));
        Check("standing still stops it", !island.IsBackward(player));
        island.Hold(player, At(90.0f), At(0.0f));
        Check("sideways after a stop is forward", !island.IsBackward(player));
    }
    {
        Island island;
        const Entity player = island.SpawnCharacter();
        island.Hold(player, At(0.0f), kNone, kFullTurnSteps);
        bool wasBackward = false;
        for (int step = 0; step < kFullTurnSteps; ++step)
        {
            island.Hold(player, At(180.0f), kNone);
            wasBackward = wasBackward || island.IsBackward(player);
        }
        Check("a quick turn around with no aim never counts as backward", !wasBackward);
    }
    {
        Island island;
        const Entity enemy = island.SpawnCharacter();
        island.Hold(enemy, At(120.0f) * 0.3f, At(0.0f));
        Check("a slow walk of length 0.3 at 120 degrees is backward too", island.IsBackward(enemy));
    }

    std::cout << "\n===== How fast it walks =====\n";
    {
        Island island;
        const Entity player = island.SpawnCharacter();
        island.Hold(player, At(0.0f), At(0.0f));
        Check("forward is 6 m/s", Near(island.Speed(player), kSpeed));
        island.Hold(player, At(180.0f), At(0.0f));
        Check("backward is 4.5 m/s, from the first step", Near(island.Speed(player), kBackwardSpeed));
        const MATH::Vec3 velocity = island.world.GetComponent<PHYSICS::VelocityComponent>(player)->metresPerSecond;
        Check("and it still moves where the player walks", Near(velocity.x, 0.0f) && Near(velocity.z, -kBackwardSpeed));
        island.Hold(player, kNone, At(0.0f));
        Check("standing is 0 m/s", Near(island.Speed(player), 0.0f));
    }
    {
        Island island;
        const Entity bossFightPlayer = island.world.CreateEntity(TransformComponent{}, PHYSICS::VelocityComponent{},
                                                                 PlayerCommandComponent{});
        island.Hold(bossFightPlayer, At(180.0f), At(0.0f), kFullTurnSteps);
        Check("with no FacingComponent, walking away from the aim is still 6 m/s",
              Near(island.Speed(bossFightPlayer), kSpeed));
        Check("and it never turns", island.Faces(bossFightPlayer, 0.0f));
    }

    std::cout << "\n" << (failures == 0 ? Pass : Fail) << checks - failures << " of " << checks
        << " checks passed" << Reset << "\n";
    return failures == 0 ? 0 : 1;
}
