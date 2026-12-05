#version 450

layout(push_constant) uniform Camera {
    mat4 viewProjection;
    vec4 planeAltitude;
    vec4 origin;
} camera;

layout(location = 0) out vec2 textureCoordinate;

const float planeHalfWidth = 100.0;
const float planeScale = 1.5;
const vec2 planeCoordinates[6] = vec2[](
    vec2(-1.0, -1.0),
    vec2( 1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0,  1.0)
);
const vec2 textureCoordinates[6] = vec2[](
    vec2(0.0, 0.0),
    vec2(1.0, 0.0),
    vec2(1.0, 1.0),
    vec2(0.0, 0.0),
    vec2(1.0, 1.0),
    vec2(0.0, 1.0)
);

void main() {
    vec2 planePosition = planeCoordinates[gl_VertexIndex] * vec2(planeHalfWidth, camera.planeAltitude.x) * planeScale;
    vec3 position = vec3(planePosition.x, 0.0, planePosition.y);
    textureCoordinate = textureCoordinates[gl_VertexIndex];
    gl_Position = camera.viewProjection * vec4(position - camera.origin.xyz, 1.0);
}
