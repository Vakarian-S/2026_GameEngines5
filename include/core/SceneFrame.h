#pragma once

#include "DrawList.h"
#include "Light.h"
#include "TeamColours.h"
#include "debug/DebugLines.h"

struct Camera;
struct SkinningList;

/**
 * Information of a frame on the scene to pass to the renderer.
 */
struct SceneFrame
{
    const Camera& camera;
    SceneLighting lighting;
    const DrawList& drawList;
    const SkinningList& skinningList;
    const DebugLines& debugLines;
    CubeMapHandle sky;
    TeamColours teamColours;
};
