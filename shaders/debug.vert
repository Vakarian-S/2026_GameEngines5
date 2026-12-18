#version 450

/* One corner of a line */
layout (location = 0) in vec3 inPosition;

/* The color of the given line corner */
layout (location = 1) in vec3 inColor;

/* The camera, read from the uniform buffer bound at set 0, binding 0. The fields match CameraUniform */
layout (set = 0, binding = 0) uniform Camera {
    mat4 view;
    mat4 projection;
    vec4 position;
} camera;

/* Passes the color to the fragment shader */
layout (location = 0) out vec3 fragColor;

void main() {
    gl_Position = camera.projection * camera.view * vec4(inPosition, 1.0);
    fragColor = inColor;
}