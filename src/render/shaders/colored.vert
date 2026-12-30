#version 440

layout(location = 0) in vec3 position;
layout(location = 1) in vec4 vertexColor;
// See PackedNormal in core/view/smooth_normals.h.
layout(location = 2) in vec4 packedNormal;

layout(location = 0) out vec3 viewPosition;
layout(location = 1) out vec4 surfaceColor;
// For smooth shading. Zero if the surface is flat.
layout(location = 2) out vec3 viewNormal;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
    // Width, height, 1 for an orthographic view, and the pixels in a point.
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
    surfaceColor = vertexColor;
    viewPosition = (viewFromModel * vec4(position, 1.0)).xyz;
    viewNormal = vec3(0.0);
    if (packedNormal.w > 0.5) {
        // This also works if the model is stretched, where the directions change in the opposite way.
        mat3 turn = mat3(viewFromModel);
        mat3 turnNormal = mat3(cross(turn[1], turn[2]), cross(turn[2], turn[0]), cross(turn[0], turn[1]));
        viewNormal = normalize(turnNormal * ((packedNormal.xyz * 255.0 - 127.0) / 127.0));
    }
    gl_Position = clipFromModel * vec4(position, 1.0);
}
