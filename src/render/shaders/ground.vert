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
    // 1 for stripes with gaps, 2 for dots.
    vec4 pattern;
};

void main() {
    place = position.xy * 2.0 - 1.0;
    // The patch is a square, and its matrix makes it large.
    grid = place * length(viewFromModel[0].xyz) / 2.0 + cut.zw;
    gl_Position = clipFromModel * vec4(position, 1.0);
}
