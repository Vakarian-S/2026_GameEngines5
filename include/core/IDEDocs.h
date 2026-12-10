#pragma once

/**
 * Namespace used to hold empty structs used as "Tags" for documenting our functions and structs, its strictly for developer
 * friendliness and has no impact on the engine's logic at all
 */
namespace DOCS
{
    /**
     * @par Netcode
     * Any functionality of code that is related to game networking.
     */
    struct Netcode {};
    
    /** @par Resource
     * Resources are pieces of global data stored as a Singleton (per World), it is the main way to access shared data or state across systems.
     */
    struct Resource {};
    
    /** @par Snapshot Interpolation 
     * Interpolation is the estimation of likely data points within the range of a known set of data points.
     * In our netcode, snapshot interpolation specifically refers to the process of smoothly transitioning between two
     * values received in snapshots. */
    struct SnapshotInterpolation {};

    /** @par Render Interpolation 
     * The process of smoothing an object's visual movement across rendered frames when its underlying simulation updates at a slower, fixed rate
     */
    struct RenderInterpolation {};
}