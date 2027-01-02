#version 450

/* The color of the line, blended between its two vertices */
layout (location = 0) in vec3 fragColor;

/* The color of the pixel */
layout (location = 0) out vec4 outColor;

void main()
{
    outColor = vec4(fragColor, 1.0);
}