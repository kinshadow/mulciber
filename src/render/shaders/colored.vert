#version 440

layout(location = 0) in vec3 position;
layout(location = 1) in vec4 vertexColor;

layout(location = 0) out vec3 viewPosition;
layout(location = 1) out vec4 surfaceColor;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
    // Width, height, 1 for an orthographic view, and the pixels in a point.
    vec4 view;
    vec4 cut;
    // 1 for stripes with gaps, 2 for dots.
    vec4 pattern;
};

void main() {
    surfaceColor = vertexColor;
    viewPosition = (viewFromModel * vec4(position, 1.0)).xyz;
    gl_Position = clipFromModel * vec4(position, 1.0);
}
