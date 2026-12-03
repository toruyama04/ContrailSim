#version 450

layout(push_constant) uniform Camera {
    mat4 viewProjection;
    vec4 planeAltitude;
} camera;

layout(location = 0) in vec3 particlePosition;
layout(location = 1) in float particleDeposited;
layout(location = 0) out float isParticleDeposited;

const float planeHalfWidth = 100.0;
const float planeScale = 1.5;

void main() {
    gl_PointSize = 10.0;
    float u = (particlePosition.x + 180.0) / 360.0;
    float v = (90.0 - particlePosition.y) / 180.0;
    float x = (2.0 * u - 1.0) * planeHalfWidth * planeScale;
    float z = (2.0 * v - 1.0) * camera.planeAltitude.x * planeScale;
    float y = particlePosition.z * camera.planeAltitude.y;
    isParticleDeposited = particleDeposited;
    gl_Position = camera.viewProjection * vec4(x, y, z, 1.0);
}
