#pragma once

/**
 * Whether Networked clients use snapshot interpolation for rendering replicated entities or not
 * @remarks @c DOCS::Resource @c DOCS::Netcode @c DOCS::SnapshotInterpolation
 */
struct SnapshotInterpolationEnabled
{
    bool on = true;
};