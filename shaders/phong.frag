#version 460
#ifdef RAY_QUERY
#extension GL_EXT_ray_query: require
layout (set = 0, binding = 2) uniform accelerationStructureEXT topLevelAccelerationStructure;
#endif 

/* Must match kMaxLights in Descriptors.h */
#define MAX_LIGHTS 64
/* Must match kMaxTeamColours in TeamColours.h */
#define MAX_TEAM_COLOURS 16
/* Offset for the shadow rays in world units along the normal */
const float kShadowRayOffset = 0.01;

/* The camera, read from set 0, binding 0. Only its position is used here */
layout (set = 0, binding = 0) uniform Camera {
    mat4 view;
    mat4 projection;
    vec4 position;
} camera;

/* One light. The fields match GpuLight */
struct Light {
/* xyz is position, w is the range */
    vec4 position;
    vec4 color;
};

/* Every light this frame, read from set 0, binding 1. The fields match LightUniform */
layout (set = 0, binding = 1) uniform Lighting {
    Light lights[MAX_LIGHTS];
    vec4 ambient;
    uint count;
} lighting;

/* The team colour table, read from set 0, binding 4. Entry 0 is white. The fields match TeamColourUniform */
layout (set = 0, binding = 4) uniform TeamColours {
    vec4 colours[MAX_TEAM_COLOURS];
} teamColours;

/* Material of the current object. The fields match MaterialUniform */
layout (set = 1, binding = 1) uniform Material {
    vec4 color;
    float shininess;
    float specularStrength;
} material;

/* The texture this draw samples: the set FrameLoop bound as set 1, binding 0 */
layout (set = 1, binding = 0) uniform sampler2D albedo;

/* The locations match the ones phong.vert writes to */
layout (location = 0) in vec3 fragWorldPosition;
layout (location = 1) in vec3 fragNormal;
layout (location = 2) in vec2 fragUV;
layout (location = 3) flat in uint fragTeamColour;

/* Location 0 is the first colour attachment, which is the swapchain image. */
layout (location = 0) out vec4 outColor;

float shadowFactor(vec3 position, vec3 lightPosition) {
    #ifdef RAY_QUERY
    /* A normalized direction makes tMin and tMax world distances. tMax ends the ray at the light */
    vec3 direction = normalize(lightPosition - position);
    float tMax = distance(lightPosition, position);
/* Skips the surface the ray starts on. */
    float tMin = 0.01;

    rayQueryEXT rayQuery;
    rayQueryInitializeEXT(rayQuery, topLevelAccelerationStructure, gl_RayFlagsTerminateOnFirstHitEXT, 0xFF,
                          position, tMin, direction, tMax);
/* Every geometry is opaque and the first hit ends the search, so one call finds any blocker */
    rayQueryProceedEXT(rayQuery);
    if (rayQueryGetIntersectionTypeEXT(rayQuery, true) == gl_RayQueryCommittedIntersectionTriangleEXT)
    {
        return 0.0;
    }
    return 1.0;
    #else
        return 1.0f;
    #endif
}

void main()
{
    vec3 normal = normalize(fragNormal);
    vec3 toCamera = normalize(camera.position.xyz - fragWorldPosition);
    vec3 surfaceColor = texture(albedo, fragUV).rgb * material.color.rgb * teamColours.colours[fragTeamColour].rgb;

/* Ambient is added once, however many lights there are */
    vec3 color = lighting.ambient.rgb * surfaceColor;

    for (uint i = 0; i < lighting.count; ++i)
    {
        vec3 toLight = lighting.lights[i].position.xyz - fragWorldPosition;
        float toLightLength = length(toLight);
    /* w is range */
        float lightRange = lighting.lights[i].position.w;
        if (toLightLength >= lightRange) continue;
        float attenuationWindow = clamp(1 - pow(toLightLength / lightRange, 4), 0.0, 1.0);
        float attenuationWindowSquared =  attenuationWindow * attenuationWindow;
        float attenuation = attenuationWindowSquared / (toLightLength * toLightLength + 1);
        vec3 toLightNormalized = toLight / toLightLength;
        vec3 lightColor = lighting.lights[i].color.rgb;

    /* Diffuse: brightest where the surface faces the light, zero once it faces away */
        float diffuse = max(dot(normal, toLightNormalized), 0.0);

    /* Specular only on the lit side. Blinn-Phong: the halfway vector sits between toLight and toCamera, and the highlight peaks where it lines up with the normal */
        if (diffuse > 0.0)
        {
        /* 0.0 when something blocks this light: its diffuse and specular drop, ambient above stays */
            float shadow = shadowFactor(fragWorldPosition + normalize(fragNormal) * kShadowRayOffset, lighting.lights[i].position.xyz);
            color += shadow * diffuse * attenuation * lightColor * surfaceColor;
            vec3 halfway = normalize(toLightNormalized + toCamera);
            float specular = pow(max(dot(normal, halfway), 0.0), material.shininess) * material.specularStrength;
        /* The highlight takes the light's colour, not the texture's */
            color += shadow * specular * attenuation * lightColor;
        }
    }
    outColor = vec4(color, 1.0);
}