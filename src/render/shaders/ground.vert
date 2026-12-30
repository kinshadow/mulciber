#version 440

layout(location = 0) in vec3 position;

// From -1 to 1 across the patch.
layout(location = 0) out vec2 place;
// In millimeters on the grid.
layout(location = 1) out vec2 grid;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
    vec4 view;
    // The step, or 0 for a patch that has only the line of an axis; the smallest power of 10 to
    // multiply it with; and where the middle of the patch is on the grid.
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
    place = position.xy * 2.0 - 1.0;
    // The patch is a square, and its matrix makes it large.
    grid = place * length(viewFromModel[0].xyz) / 2.0 + cut.zw;
    gl_Position = clipFromModel * vec4(position, 1.0);
}
