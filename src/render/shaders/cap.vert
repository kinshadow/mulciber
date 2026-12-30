#version 440

layout(location = 0) in vec3 position;

layout(location = 0) out vec3 viewPosition;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
    // Width, height, 1 for an orthographic view, and the pixels in a point.
    vec4 view;
    vec4 cut;
    // First 1 for stripes with gaps, 2 for dots, or 3 for what is selected. Then 1 if triangles are
    // seen from outside when they look to the front, -1 if it is the other way, and 0 if overhangs
    // aren't shown. Then how thick lines are, and how much nearer they are drawn.
    vec4 pattern;
    // The height of a point in the view is dot(up, point), for the overhangs.
    vec4 up;
    // The last is the cosine of the angle to the ground. What is flatter gets the color.
    vec4 overhang;
};

void main() {
    viewPosition = (viewFromModel * vec4(position, 1.0)).xyz;
    gl_Position = clipFromModel * vec4(position, 1.0);
}
