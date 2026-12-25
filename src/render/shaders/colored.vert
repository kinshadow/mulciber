#version 440

layout(location = 0) in vec3 position;
layout(location = 1) in vec4 vertexColor;

layout(location = 0) out vec3 viewPosition;
layout(location = 1) out vec4 surfaceColor;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
    // Width, height, and 1 for an orthographic view.
    vec4 view;
};

void main() {
    surfaceColor = vertexColor;
    viewPosition = (viewFromModel * vec4(position, 1.0)).xyz;
    gl_Position = clipFromModel * vec4(position, 1.0);
}
