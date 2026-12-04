#version 330 core

#include "noise.glsl"

layout(location = 0) in vec3 vVertex;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUV;

uniform mat4  uModel;
uniform mat4  uView;
uniform mat4  uProjection;

uniform int   uNoiseType;
uniform int   uFadeMode;
uniform int   uOctaves;
uniform float uPersistence;
uniform float uLacunarity;
uniform float uFrequency;
uniform float uWarpStrength;
uniform float uTime;
uniform int   uAnimate;

uniform float uTerrainHeight;
uniform float uTerrainSize;

out vec3 fObjPos;
out vec3 fWorldPos;
out vec3 fNormal;
out vec2 fUV;
out float fHeight;     // 0 = lowest, 1 = highest
out float fSlope;      // n.y, 1 = flat
out float fTime;

float terrainHeight(vec2 xz) {
    vec3 p = vec3(xz.x, 0.0, xz.y) * uFrequency;
    if (uAnimate == 1) {
        p.z += uTime * 0.08;
    }
    if (uWarpStrength > 0.001) {
        p = domainWarp(p, uOctaves, uPersistence, uLacunarity,
                       uNoiseType, uFadeMode, uWarpStrength);
    }
    float n = fbm(p, uOctaves, uPersistence, uLacunarity, uNoiseType, uFadeMode);
    // A gentle ridge term adds mountain-like structure without changing cost much.
    float ridge = 1.0 - abs(fbm(p * 1.7 + vec3(7.3, 0.0, 2.1),
                                min(uOctaves, 6), uPersistence,
                                uLacunarity, uNoiseType, uFadeMode));
    float h = clamp(0.5 + 0.85 * n, 0.0, 1.0);
    h = mix(h, h * (0.65 + 0.35 * ridge), 0.25);
    return h * uTerrainHeight;
}

void main() {
    vec3 pos = vVertex;
    pos.y = terrainHeight(pos.xz);

    float e = max(uTerrainSize / 512.0, 0.001);
    float hL = terrainHeight(pos.xz - vec2(e, 0.0));
    float hR = terrainHeight(pos.xz + vec2(e, 0.0));
    float hD = terrainHeight(pos.xz - vec2(0.0, e));
    float hU = terrainHeight(pos.xz + vec2(0.0, e));
    vec3 n = normalize(vec3(hL - hR, 2.0 * e, hD - hU));

    vec4 world = uModel * vec4(pos, 1.0);
    fObjPos = pos;
    fWorldPos = world.xyz;
    fNormal = mat3(uModel) * n;
    fUV = vUV;
    fHeight = pos.y / max(uTerrainHeight, 0.001);
    fSlope = n.y;
    fTime = uTime;

    gl_Position = uProjection * uView * world;
}
