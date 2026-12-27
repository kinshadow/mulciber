#version 440

layout(location = 0) in vec3 position;

// How far above the plane of the section.
layout(location = 0) out float height;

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
    height = dot(cut, viewFromModel * vec4(position, 1.0));
    gl_Position = clipFromModel * vec4(position, 1.0);
}
