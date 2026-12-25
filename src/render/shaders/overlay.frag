#version 440

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
    vec4 viewSize;
};

void main() {
    fragColor = vec4(color.rgb * color.a, color.a);
}
