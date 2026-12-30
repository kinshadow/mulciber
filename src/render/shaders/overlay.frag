#version 440

layout(location = 0) in float height;
layout(location = 1) in vec3 nearness;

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

void main() {
    // Reading it across the screen must come first, since pixels that end have no neighbors.
    vec3 perPixel = max(fwidth(nearness), vec3(1e-6));
    if (height > 0.0)
        discard;
    float alpha = color.a;
    if (pattern.x > 2.5) {
        // Lines along the sides of the triangles, and a light tint that the surface is seen through.
        // Where triangles are too small on the screen, the lines would hide it, so they fade.
        vec3 fromSide = nearness / (perPixel * view.w);
        float nearest = min(min(fromSide.x, fromSide.y), fromSide.z);
        float size = 1.0 / (max(max(perPixel.x, perPixel.y), perPixel.z) * view.w);
        float room = smoothstep(4.0, 14.0, size);
        float line = 0.9 * room * (1.0 - smoothstep(0.6, 1.4, nearest));
        alpha *= max(line, mix(0.28, 0.16, room));
    }
    fragColor = vec4(color.rgb * alpha, alpha);
}
