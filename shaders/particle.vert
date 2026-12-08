#version 450

layout(push_constant) uniform Camera {
    mat4 viewProjection;
    vec4 planeAltitude;
    vec4 origin;
} camera;

layout(location = 0) in vec3 particlePosition;
layout(location = 1) in float particleMaturePlume;
layout(location = 2) in float particleIntensity;
layout(location = 3) in float particleSpriteScale;
layout(location = 0) out float isParticleMaturePlume;
layout(location = 1) out float intensity;

void main() {
    gl_PointSize = min(camera.planeAltitude.w * particleSpriteScale, camera.origin.w);
    isParticleMaturePlume = particleMaturePlume;
    intensity = clamp(particleIntensity, 0.01, 1.0) * camera.planeAltitude.z;
    gl_Position = camera.viewProjection * vec4(particlePosition, 1.0);
}
