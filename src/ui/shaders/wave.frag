#version 440

// Vulkan-style GLSL. qt_add_shaders translates it for each graphics API.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

// The first two members are filled in by Qt; the rest match properties of the ShaderEffect.
layout(std140, binding = 0) uniform buf {
  mat4 qt_Matrix;
  float qt_Opacity;
  float phase;
  float frequency;
  vec4 lineColor;
  vec4 backgroundColor;
};

void main() {
  float wave = 0.5 + 0.35 * sin(qt_TexCoord0.x * frequency * 6.2831853 + phase);
  float line = 1.0 - smoothstep(0.01, 0.03, abs(qt_TexCoord0.y - wave));
  fragColor = mix(backgroundColor, lineColor, line) * qt_Opacity;
}
