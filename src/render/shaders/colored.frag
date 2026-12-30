#version 440

layout(location = 0) in vec3 viewPosition;
layout(location = 1) in vec4 surfaceColor;
// Zero if the surface is flat.
layout(location = 2) in vec3 viewNormal;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Block {
    mat4 clipFromModel;
    mat4 viewFromModel;
    vec4 color;
    // Width, height, 1 for an orthographic view, and the pixels in a point.
    vec4 view;
    // The plane of the section, seen from the camera. What is above it isn't drawn.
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

bool needsSupport(vec3 towardCamera) {
    // Inside of an object, such as in a section, a surface is seen from behind.
    bool isOutside = gl_FrontFacing == (pattern.y > 0.0);
    return pattern.y != 0.0 && isOutside && -dot(up.xyz, towardCamera) > overhang.w &&
           dot(up, vec4(viewPosition, 1.0)) >= 0.0;
}

void main() {
    // Reading it across the screen must come first, since pixels that end have no neighbors.
    vec3 across = cross(dFdx(viewPosition), dFdy(viewPosition));
    if (dot(cut, vec4(viewPosition, 1.0)) > 0.0)
        discard;
    // The face's direction, from how the position changes across the screen. Vertices can then be
    // shared between faces.
    vec3 normal = normalize(across);
    // Which way the screen's y axis points differs between graphics APIs, so turn it to the camera.
    vec3 lineOfSight = view.z > 0.5 ? vec3(0.0, 0.0, -1.0) : viewPosition;
    if (dot(normal, lineOfSight) > 0.0)
        normal = -normal;

    // Which way it looks for the light. Overhangs need what it really is.
    vec3 lit = normal;
    if (dot(viewNormal, viewNormal) > 0.01) {
        lit = normalize(viewNormal);
        if (dot(lit, normal) < 0.0)
            lit = -lit;
    }

    const vec3 keyLight = vec3(0.35, 0.60, 0.72);
    const vec3 fillLight = vec3(-0.70, 0.10, 0.70);
    float light = 0.30 + 0.60 * max(dot(lit, keyLight), 0.0) + 0.20 * max(dot(lit, fillLight), 0.0);
    light = min(light, 1.0);
    float alpha = color.a;
    if (pattern.x > 1.5) {
        vec2 fromDot = fract(gl_FragCoord.xy / (7.0 * view.w)) - 0.5;
        light *= 1.0 - 0.3 * (1.0 - smoothstep(0.16, 0.26, length(fromDot)));
    } else if (pattern.x > 0.5) {
        float place = fract((gl_FragCoord.x - gl_FragCoord.y) / (12.0 * view.w));
        alpha *= mix(0.25, 1.0, smoothstep(0.20, 0.30, abs(place - 0.5)));
    }
    vec3 surface = surfaceColor.rgb;
    if (needsSupport(normal)) {
        float place = fract((gl_FragCoord.x + gl_FragCoord.y) / (8.0 * view.w));
        surface = mix(overhang.rgb, surface, 0.45 * smoothstep(0.25, 0.35, abs(place - 0.5)));
        // What looks down is often dark.
        light = max(light, 0.7);
    }
    fragColor = vec4(surface * light * alpha, alpha);
}
