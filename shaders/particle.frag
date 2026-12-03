#version 450

layout(location = 0) in float isParticleDeposited;
layout(location = 0) out vec4 fragmentColor;

void main() {
    fragmentColor = isParticleDeposited > 0.5
        ? vec4(0.55, 0.62, 0.72, 1.0)
        : vec4(0.0, 0.0, 1.0, 1.0);
}
