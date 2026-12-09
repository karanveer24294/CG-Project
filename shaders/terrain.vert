#version 330 core

layout(location = 0) in vec3 vVertex;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUV;

uniform mat4  uModel;
uniform mat4  uView;
uniform mat4  uProjection;

uniform float uTerrainHeight;
uniform float uTerrainSize;

// ShaderToy-reference FBM controls
uniform float uTerrainOpt[6];
uniform int   uTerrainFbmLayers;

out vec3 fObjPos;
out vec3 fWorldPos;
out vec3 fNormal;
out vec2 fUV;
out float fHeight;     // 0 = lowest, 1 = highest (normalized)
out float fSlope;      // n.y, 1 = flat
out float fTime;

uniform float uTime;

// --- Hash/noise ported from ShaderToy reference ---
float hash11(float x) {
    uint bits = floatBitsToUint(x);
    uint rng_state = bits;
    rng_state = rng_state * 747796405u + 2891336453u;
    uint word = ((rng_state >> ((rng_state >> 28u) + 4u)) ^ rng_state) * 277803737u;
    uint h = (word >> 22u) ^ word;
    return float(h) / 4294967296.0;
}

float hash12(vec2 p) {
    return fract(16.0 * hash11(p.x) + 16.0 * hash11(p.y));
}

float valueNoise2D(vec2 inp) {
    vec2 i = floor(inp);
    vec2 f = fract(inp);
    vec2 u = f * f * (3.0 - 2.0 * f);

    float a = hash12(i);
    float b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0));
    float d = hash12(i + vec2(1.0, 1.0));

    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

// Reference-style terrain FBM (6 weighted layers, rotated)
float getTerrainHeight(vec2 xz, int lod) {
    float G = exp2(-1.75);
    float f = 0.015625;
    float a = 12.0;
    float t = 0.0;
    mat2 rot = mat2(vec2(-0.439939, 0.898027), vec2(-0.898027, -0.439939));
    for (int i = 0; i < 6; ++i) {
        if (i >= lod) break;
        xz = rot * xz;
        t += uTerrainOpt[i] * a * valueNoise2D(f * xz);
        f *= 4.0;
        a *= G;
    }
    return t;
}

float terrainHeight(vec2 xz) {
    // Map world xz to reference-like coordinates.
    vec2 p = xz * 3.0;
    float h = getTerrainHeight(p, clamp(uTerrainFbmLayers, 1, 6));
    // Normalize to a 0..~1 range for default weights, then scale by uTerrainHeight.
    // Divisor chosen so default weights produce mostly grass/dry with snow only on peaks.
    return (h / 16.0) * uTerrainHeight;
}

void main() {
    vec3 pos = vVertex;
    pos.y = terrainHeight(pos.xz);

    float e = max(uTerrainSize / 512.0, 0.01);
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
