#version 440

layout(location = 0) in float height;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
    vec4 view;
    vec4 cut;
    // 1 for stripes with gaps, 2 for dots.
    vec4 pattern;
};

void main() {
    if (height > 0.0)
        discard;
    fragColor = vec4(color.rgb * color.a, color.a);
}
