#version 440

layout(location = 0) in vec3 viewPosition;
layout(location = 1) in vec4 surfaceColor;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
    // Width, height, and 1 for an orthographic view.
    vec4 view;
};

void main() {
    // The face's direction, from how the position changes across the screen. Vertices can then be
    // shared between faces.
    vec3 normal = normalize(cross(dFdx(viewPosition), dFdy(viewPosition)));
    // Which way the screen's y axis points differs between graphics APIs, so turn it to the camera.
    vec3 lineOfSight = view.z > 0.5 ? vec3(0.0, 0.0, -1.0) : viewPosition;
    if (dot(normal, lineOfSight) > 0.0)
        normal = -normal;

    const vec3 keyLight = vec3(0.35, 0.60, 0.72);
    const vec3 fillLight = vec3(-0.70, 0.10, 0.70);
    float light = 0.30 + 0.60 * max(dot(normal, keyLight), 0.0) + 0.20 * max(dot(normal, fillLight), 0.0);
    fragColor = vec4(surfaceColor.rgb * min(light, 1.0) * color.a, color.a);
}
