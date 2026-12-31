#pragma once

#include "Handles.h"
#include "Vector.h"

/** What a material is made of. The store copies it into GPU memory once, when the material is created. */
struct MaterialDesc
{
    /** The texture the surface shows. */
    TextureHandle albedo;
    /** How tight the highlight is. Higher values make a smaller, sharper highlight. */
    float shininess;
    /** How bright the highlight is, from 0 for none to 1 for the light's full colour. */
    float specularStrength;
    /** Colour value multiplied to the texture, defaults to white */
    MATH::Vec3 colour = MATH::Vec3(1.0f, 1.0f, 1.0f);
};
