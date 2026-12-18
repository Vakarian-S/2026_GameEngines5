#version 450

/* Color to paint a corner */
layout (location = 0) in vec3 fragColor;

/* The color of the pixel */
layout (location = 0) out vec4 outColor;

void main()
{
    outColor = vec4(fragColor, 1.0);
}