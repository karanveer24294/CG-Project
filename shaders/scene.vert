#version 330 core

layout(location = 0) in vec3 vVertex;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUV;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;

out vec3 fObjPos;
out vec3 fWorldPos;
out vec3 fNormal;
out vec2 fUV;

void main() {
    vec4 world = uModel * vec4(vVertex, 1.0);
    fObjPos = vVertex;
    fWorldPos = world.xyz;
    fNormal = mat3(uModel) * vNormal;
    fUV = vUV;
    gl_Position = uProjection * uView * world;
}
