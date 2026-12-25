#version 440

layout(location = 0) in vec3 position;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
};

void main() {
    gl_Position = clipFromModel * vec4(position, 1.0);
}
