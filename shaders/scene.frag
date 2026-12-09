#version 330 core

#include "noise.glsl"

in vec3 fObjPos;
in vec3 fWorldPos;
in vec3 fNormal;
in vec2 fUV;

out vec4 outColor;

uniform vec3  uCameraPos;
uniform vec3  uLightDir;       // direction from the light towards the scene
uniform vec3  uLightColor;
uniform vec3  uAmbientColor;
uniform float uShininess;

uniform int   uMaterial;       // 0 marble, 1 wood, 2 clouds, 3 stone, 4 raw noise, 5 plain, 6 brick
uniform int   uNoiseType;      // 0 value, 1 Perlin, 2 simplex
uniform int   uFadeMode;       // 0 quintic, 1 cubic
uniform int   uOctaves;
uniform float uPersistence;
uniform float uLacunarity;
uniform float uFrequency;
uniform float uWarpStrength;
uniform float uTime;
uniform int   uAnimate;

uniform int   uBumpEnabled;
uniform float uBumpStrength;
uniform int   uDebugNormals;

vec3 plainColor() {
    return vec3(0.20, 0.21, 0.23);
}

vec3 marbleColor(vec3 p) {
    float t = turbulence(p * 0.45, uOctaves, uPersistence, uLacunarity,
                         uNoiseType, uFadeMode);
    float phase = (p.x + 0.35 * p.z) * 3.5 + 8.0 * t;
    float band = 0.5 + 0.5 * sin(phase);

    vec3 stone = mix(vec3(0.86, 0.86, 0.83), vec3(0.98, 0.97, 0.93), band);
    vec3 vein = vec3(0.10, 0.12, 0.16);
    float veinMask = smoothstep(0.84, 0.99, 1.0 - abs(band * 2.0 - 1.0));
    float fine = 0.5 + 0.9 * fbm(p * 5.0, uOctaves, uPersistence, uLacunarity,
                                 uNoiseType, uFadeMode);
    return mix(stone, vein, 0.85 * veinMask) * (0.90 + 0.10 * fine);
}

vec3 woodColor(vec3 p) {
    float warp = fbm(p * 0.35 + vec3(0.0, uTime * 0.03, 0.0),
                     uOctaves, uPersistence, uLacunarity, uNoiseType, uFadeMode);
    float rings = length(p.xz) * 7.0 + 2.5 * warp + p.y * 0.35;
    float ring = 0.5 + 0.5 * sin(rings);
    ring = pow(ring, 1.6);

    float grain = fbm(vec3(p.x * 8.0, p.y * 1.2, p.z * 8.0),
                      min(uOctaves, 8), uPersistence, uLacunarity,
                      uNoiseType, uFadeMode);
    vec3 dark  = vec3(0.24, 0.10, 0.035);
    vec3 light = vec3(0.67, 0.39, 0.16);
    return mix(dark, light, ring) * (0.88 + 0.12 * (0.5 + 0.5 * grain));
}

vec3 cloudColor(vec3 p) {
    vec3 q = p + vec3(0.0, 0.0, uTime * 0.18);
    if (uWarpStrength > 0.001) {
        q = domainWarp(q, uOctaves, uPersistence, uLacunarity,
                       uNoiseType, uFadeMode, uWarpStrength);
    }
    float f = clamp(0.5 + 1.45 * fbm(q, uOctaves, uPersistence, uLacunarity,
                                     uNoiseType, uFadeMode), 0.0, 1.0);
    float density = smoothstep(0.30, 0.72, f);
    float wisps = smoothstep(0.45, 0.68, 0.5 + 1.2 * fbm(q * 2.7 + vec3(3.1),
                                                            uOctaves, uPersistence,
                                                            uLacunarity, uNoiseType,
                                                            uFadeMode));
    vec3 shadow = vec3(0.16, 0.25, 0.40);
    vec3 lit    = vec3(0.98, 0.99, 1.00);
    return mix(shadow, lit, clamp(0.75 * density + 0.25 * wisps, 0.0, 1.0));
}

vec3 stoneColor(vec3 p) {
    float f = clamp(0.5 + 0.95 * fbm(p * 1.4, uOctaves, uPersistence, uLacunarity,
                                     uNoiseType, uFadeMode), 0.0, 1.0);
    float cracks = fbm(p * 4.5 + vec3(11.0), uOctaves, uPersistence, uLacunarity,
                       uNoiseType, uFadeMode);
    float crackMask = 1.0 - smoothstep(0.0, 0.055, abs(cracks));
    vec3 dark  = vec3(0.16, 0.15, 0.14);
    vec3 light = vec3(0.57, 0.54, 0.49);
    return mix(dark, light, f) * (1.0 - 0.40 * crackMask);
}

vec3 rawNoiseColor(vec3 p) {
    float n = fbm(p, uOctaves, uPersistence, uLacunarity, uNoiseType, uFadeMode);
    return vec3(clamp(0.5 + 1.1 * n, 0.0, 1.0));
}

// -----------------------------------------------------------------------------
// Brick material.  This is a port of the brick_texture() shader from the
// earlier version of the project.  The original used world-space coordinates
// for the running-bond layout and UVs for the colour/moss fBm; both are kept
// so the characteristic orange brick, dark mortar and green moss are unchanged.
// A triplanar axis selection lets the same material read correctly on the wall,
// cube and sphere used by the demos.
// -----------------------------------------------------------------------------
vec2 brickHash2(vec2 p) {
    p = vec2(dot(p, vec2(127.1, 311.7)),
             dot(p, vec2(269.5, 183.3)));
    return -1.0 + 2.0 * fract(sin(p) * 43758.5453123);
}

float brickPerlin(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);

    float a = dot(brickHash2(i + vec2(0.0, 0.0)), f - vec2(0.0, 0.0));
    float b = dot(brickHash2(i + vec2(1.0, 0.0)), f - vec2(1.0, 0.0));
    float c = dot(brickHash2(i + vec2(0.0, 1.0)), f - vec2(0.0, 1.0));
    float d = dot(brickHash2(i + vec2(1.0, 1.0)), f - vec2(1.0, 1.0));

    return 0.5 + 0.5 * mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float brickFbm(vec2 p, int octaves) {
    float sum = 0.0;
    float amp = 0.5;
    float total = 0.0;
    for (int i = 0; i < 8; ++i) {
        if (i >= octaves) break;
        sum += amp * brickPerlin(p);
        total += amp;
        p *= 2.0;
        amp *= 0.5;
    }
    return sum / max(total, 1e-5);
}

uint brickRand(uint x) {
    uint s = 723848398u * x + 239034238u;
    s = ((s >> ((s >> 28u) + 4u)) ^ s) + 234239094u;
    s = (s >> 28u) ^ s;
    return s;
}

float brickRand01(float x) {
    return float(brickRand(uint(int(floor(x))))) / 4294967295.0;
}

vec3 brickColor(vec3 worldPos, vec3 n) {
    // Running-bond proportions from the original shader.
    const float vTile = 1.5;
    const float vIndent = 0.3;
    const float hTile = 4.0;
    const float hIndent = (vTile * vIndent) / hTile;

    vec3 baseCol = vec3(0.7373, 0.3098, 0.0941);
    baseCol *= brickFbm(fUV * 16.0, 2) * brickFbm(fUV * 128.0, 4);

    vec3 green = vec3(0.6902, 0.9882, 0.4745);
    green *= brickFbm(fUV * 32.0 + vec2(1232.1123, 3232.123), 2) *
             brickFbm(fUV * 64.0 + vec2(24233.2334, 2534.342), 2);

    // Pick the two world axes that span the surface.  This makes the bricks
    // run horizontally on the gallery wall while keeping the pattern coherent
    // on the cube faces and the sphere used by Demo 4.
    vec3 an = abs(n);
    vec2 q;
    if (an.y > max(an.x, an.z)) {
        q = worldPos.xz;
    } else if (an.x > an.z) {
        q = worldPos.zy;
    } else {
        q = worldPos.xy;
    }
    float vertical = q.y;
    float horizontal = q.x;

    vec3 finalCol = baseCol;

    // Horizontal mortar lines.
    float pnt = mod(vertical, vTile);
    if (pnt < vTile * vIndent) {
        pnt = abs(pnt - vTile * vIndent * 0.5) / (vTile * vIndent * 0.5);
        finalCol *= pow(pnt, 0.3);
    }

    // Vertical mortar lines, offset per row.
    float row = floor((vertical / vTile) - (vIndent * 0.5));
    float offset = brickRand01(row) * 5.0 * hTile * sin(123134.3423);
    pnt = mod(horizontal + offset, hTile);
    if (pnt < hTile * hIndent) {
        pnt = abs(pnt - hTile * hIndent * 0.5) / (hTile * hIndent * 0.5);
        finalCol *= pow(pnt, 0.3);
    }

    // Moss on brick faces and in the mortar.
    float moss = brickFbm(fUV * 32.0, 2);
    if (length(finalCol) > 0.15) {
        if (moss > 0.55) finalCol = green * 0.3;
    } else {
        if (moss > 0.45) finalCol = green * 0.2;
    }

    return finalCol;
}

vec3 treeLeafColor(vec3 p) {
    float n = fbm(p * 0.8, 4, 0.5, 2.0, uNoiseType, uFadeMode);
    return mix(vec3(0.10, 0.28, 0.08), vec3(0.20, 0.45, 0.12), clamp(0.5 + 0.5 * n, 0.0, 1.0));
}

vec3 materialColor(vec3 p, vec3 n) {
    if (uMaterial == 0) return marbleColor(p);
    if (uMaterial == 1) return woodColor(p);
    if (uMaterial == 2) return cloudColor(p);
    if (uMaterial == 3) return stoneColor(p);
    if (uMaterial == 4) return rawNoiseColor(p);
    if (uMaterial == 6) return brickColor(fWorldPos, n);
    if (uMaterial == 7) return vec3(0.28, 0.16, 0.10);
    if (uMaterial == 8) return treeLeafColor(p);
    return plainColor();
}

void main() {
    vec3 p = fObjPos * uFrequency;
    if (uAnimate == 1 && uMaterial == 2) {
        p += vec3(0.0, 0.0, uTime * 0.12);
    }

    vec3 N = normalize(fNormal);
    vec3 baseColor = materialColor(p, N);

    if (uBumpEnabled == 1 && uMaterial != 5 && uMaterial != 6) {
        N = bumpNormal(p, N, 0.015, uBumpStrength,
                       uOctaves, uPersistence, uLacunarity,
                       uNoiseType, uFadeMode);
    }

    if (uDebugNormals == 1) {
        outColor = vec4(N * 0.5 + 0.5, 1.0);
        return;
    }

    vec3 L = normalize(-uLightDir);
    vec3 V = normalize(uCameraPos - fWorldPos);
    vec3 H = normalize(L + V);
    float ndl = max(dot(N, L), 0.0);
    float spec = pow(max(dot(N, H), 0.0), max(uShininess, 1.0));

    vec3 color = baseColor * (uAmbientColor + uLightColor * ndl);
    color += uLightColor * spec * 0.32;
    color += baseColor * vec3(0.035, 0.045, 0.060); // subtle sky fill

    // Approximate sRGB output.
    color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
    outColor = vec4(color, 1.0);
}
