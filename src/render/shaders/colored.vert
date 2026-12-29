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
    // First 1 for stripes with gaps, or 2 for dots. Then 1 if triangles are seen from outside when
    // they look to the front, -1 if it is the other way, and 0 if overhangs aren't shown.
    vec4 pattern;
    // The height of a point in the view is dot(up, point), for the overhangs.
    vec4 up;
    // The last is the cosine of the angle to the ground. What is flatter gets the color.
    vec4 overhang;
};

void main() {
    surfaceColor = vertexColor;
    viewPosition = (viewFromModel * vec4(position, 1.0)).xyz;
    gl_Position = clipFromModel * vec4(position, 1.0);
}
