#version 440

// The inside of what a section cuts through. Stripes tell it from a surface.

layout(location = 0) in vec3 viewPosition;

layout(location = 0) out vec4 fragColor;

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
    const float stripeWidth = 9.0;
    float place = fract((gl_FragCoord.x + gl_FragCoord.y) / (stripeWidth * view.w));
    float stripe = smoothstep(0.30, 0.45, abs(place - 0.5));
    fragColor = vec4(color.rgb * mix(0.85, 0.60, stripe) * color.a, color.a);
}
