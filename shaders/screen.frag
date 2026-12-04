#version 330 core

#include "noise.glsl"

in vec2 fUV;
out vec4 outColor;

uniform int   uNoiseType;
uniform int   uFadeMode;
uniform int   uOctaves;
uniform float uPersistence;
uniform float uLacunarity;
uniform float uFrequency;
uniform float uWarpStrength;
uniform float uTime;
uniform int   uAnimate;

uniform int   uViewMode;       // 0 raw, 1 fBm, 2 turbulence, 3 domain warp, 4 gradient, 5 colour ramp
uniform float uViewScale;
uniform float uAspect;

uniform int   uRawOutput;      // experiment harness: unnormalised fBm, fixed scale
uniform float uReferenceScale; // 1 / sum_{i=0}^{11} p^i

vec3 palette(float t) {
    // Compact cosine palette; good for visual inspection of smooth fields.
    t = clamp(t, 0.0, 1.0);
    return clamp(vec3(
        0.5 + 0.5 * cos(6.28318 * (t + 0.00)),
        0.5 + 0.5 * cos(6.28318 * (t + 0.33)),
        0.5 + 0.5 * cos(6.28318 * (t + 0.67))
    ), 0.0, 1.0);
}

void main() {
    vec2 p = (fUV - 0.5) * 2.0 * uViewScale * vec2(uAspect, 1.0);
    p *= uFrequency;

    if (uAnimate == 1) {
        p += vec2(uTime * 0.15, uTime * 0.06);
    }

    float value = 0.0;

    if (uViewMode == 0) {
        value = baseNoise(p, uNoiseType, uFadeMode);
    } else if (uViewMode == 1) {
        if (uRawOutput == 1) {
            value = fbmRaw(p, uOctaves, uPersistence, uLacunarity,
                           uNoiseType, uFadeMode) * uReferenceScale;
        } else {
            value = 2.0 * fbm(p, uOctaves, uPersistence, uLacunarity,
                              uNoiseType, uFadeMode);
        }
    } else if (uViewMode == 2) {
        value = 2.4 * turbulence(p, uOctaves, uPersistence, uLacunarity,
                                 uNoiseType, uFadeMode) - 0.80;
    } else if (uViewMode == 3) {
        vec2 q = p;
        if (uWarpStrength > 0.001) {
            q = domainWarp(p, uOctaves, uPersistence, uLacunarity,
                           uNoiseType, uFadeMode, uWarpStrength);
        }
        value = 2.0 * fbm(q, uOctaves, uPersistence, uLacunarity,
                          uNoiseType, uFadeMode);
    } else if (uViewMode == 4) {
        float g = fbmGradientMagnitude(p, 0.008, uOctaves, uPersistence,
                                       uLacunarity, uNoiseType, uFadeMode);
        value = 1.0 - exp(-1.1 * g);
        value = 2.0 * value - 1.0;
    } else {
        value = 2.0 * fbm(p, uOctaves, uPersistence, uLacunarity,
                          uNoiseType, uFadeMode);
    }

    if (uViewMode == 5) {
        vec3 c = palette(0.5 + 0.5 * value);
        outColor = vec4(c, 1.0);
    } else {
        float g = clamp(0.5 + 0.5 * value, 0.0, 1.0);
        outColor = vec4(vec3(g), 1.0);
    }
}
