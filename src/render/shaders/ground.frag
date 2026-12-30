#version 440

layout(location = 0) in vec2 place;
layout(location = 1) in vec2 grid;

layout(location = 0) out vec4 fragColor;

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

// How much of a pixel is covered by the lines at each multiple of `spacing`, for each direction.
vec2 lines(float spacing, vec2 pixel) {
    vec2 away = abs(fract(grid / spacing - 0.5) - 0.5) * spacing / pixel;
    return clamp(view.w * 0.5 + 0.5 - away, 0.0, 1.0);
}

void main() {
    // How many millimeters a pixel is, in each direction of the grid.
    vec2 pixel = max(vec2(length(vec2(dFdx(grid.x), dFdy(grid.x))), length(vec2(dFdx(grid.y), dFdy(grid.y)))), vec2(1e-9));
    float shown = 0.0;
    if (cut.x == 0.0) {
        shown = clamp(view.w * 0.9 + 0.5 - abs(grid.y) / pixel.y, 0.0, 1.0);
    } else {
        // Lines come and go slowly while their distance on the screen changes. A step has its full
        // strength at 40 points, and is gone at 4.
        float dense = max(pixel.x, pixel.y) * view.w * 40.0 / cut.x;
        float level = max(log(dense) / log(10.0), cut.y);
        float gone = fract(level);
        float spacing = cut.x * pow(10.0, floor(level));
        vec2 small = lines(spacing, pixel) * 0.45 * (1.0 - gone);
        vec2 middle = lines(spacing * 10.0, pixel) * mix(1.0, 0.45, gone);
        vec2 large = lines(spacing * 100.0, pixel);
        vec2 both = max(max(small, middle), large);
        shown = max(both.x, both.y);
    }
    shown *= 1.0 - smoothstep(0.2, 1.0, length(place));
    fragColor = vec4(color.rgb, 1.0) * color.a * shown;
}
