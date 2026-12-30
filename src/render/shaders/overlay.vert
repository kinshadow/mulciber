#version 440

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 toward;
layout(location = 2) in vec2 offset;

// How far above the plane of the section.
layout(location = 0) out float height;
// How near to each corner of the triangle, for what is selected. All three together are 1.
layout(location = 1) out vec3 nearness;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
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
    height = dot(cut, viewFromModel * vec4(position, 1.0));
    vec4 start = clipFromModel * vec4(position, 1.0);
    if (pattern.x > 2.5) {
        nearness = vec3(offset, 1.0 - offset.x - offset.y);
        gl_Position = start;
        return;
    }
    nearness = vec3(0.0);
    vec4 end = clipFromModel * vec4(toward, 1.0);
    // The direction on the screen. Nothing sensible can be said if an end is behind the camera.
    vec2 along = vec2(1.0, 0.0);
    if (start.w > 0.0 && end.w > 0.0) {
        vec2 difference = (end.xy / end.w - start.xy / start.w) * view.xy;
        if (length(difference) > 0.001)
            along = normalize(difference);
    }
    vec2 moved = (along * offset.x + vec2(-along.y, along.x) * offset.y) * pattern.z;
    // Clip space is 2 wide and 2 high.
    // Nearer, or half of a line on a bent surface would be inside it.
    gl_Position = start + vec4(moved * 2.0 / view.xy * start.w, pattern.w, 0.0);
}
