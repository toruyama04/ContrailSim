#version 450

layout(location = 0) in float isParticleMaturePlume;
layout(location = 1) in float intensity;
layout(location = 0) out vec4 fragmentColor;

void main() {
    vec2 p = 2.0 * gl_PointCoord - 1.0;
    float r2 = dot(p, p);

    float glow = max((exp(-4.0 * r2) - exp(-4.0)) / (1.0 - exp(-4.0)), 0.0);
    float opacityScale = isParticleMaturePlume > 0.5 ? 0.3 : 0.1;
    float alpha = clamp(intensity * glow * opacityScale, 0.0, 1.0);
    vec3 color = isParticleMaturePlume > 0.5 ? vec3(0.55, 0.62, 0.72) : vec3(0.0, 0.0, 1.0);
    fragmentColor = vec4(color, alpha);
}
