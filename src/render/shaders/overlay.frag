#version 440

layout(location = 0) in float height;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
    vec4 view;
    vec4 cut;
    // First 1 for stripes with gaps, or 2 for dots. Then 1 if triangles are seen from outside when
    // they look to the front, -1 if it is the other way, and 0 if overhangs aren't shown.
    vec4 pattern;
    // The height of a point in the view is dot(up, point), for the overhangs.
    vec4 up;
    // The last is the cosine of the angle to the ground. What is flatter gets the color.
    vec4 overhang;
};

void main() {
    if (height > 0.0)
        discard;
    if (pattern.x > 1.5) {
        // Dots with a white rim, which can be seen on every color. Between them is the surface.
        vec2 place = gl_FragCoord.xy / (9.0 * view.w);
        place.x += 0.5 * mod(floor(place.y), 2.0);
        float fromDot = length(fract(place) - 0.5);
        float alpha = 1.0 - smoothstep(0.28, 0.36, fromDot);
        fragColor = vec4(mix(color.rgb, vec3(1.0), smoothstep(0.16, 0.22, fromDot)) * alpha, alpha);
        return;
    }
    fragColor = vec4(color.rgb * color.a, color.a);
}
