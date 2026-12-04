// -----------------------------------------------------------------------------
// noise.glsl -- shared procedural noise library for the CG_04 project.
//
// Implements, behind a common interface:
//   * integer-hash value noise (2D / 3D)
//   * gradient (Perlin) noise with cubic or quintic fade (2D / 3D)
//   * simplex noise (2D / 3D, hash based, no permutation table)
//   * fBm and turbulence fractal sums
//   * domain warping and a finite-difference gradient for bump mapping
//
// This file is textually included by the GLSL shaders (see utils.cpp).
// -----------------------------------------------------------------------------
#ifndef PROCEDURAL_NOISE_GLSL
#define PROCEDURAL_NOISE_GLSL

const int NOISE_MAX_OCTAVES = 12;
const float NOISE_PI = 3.14159265358979323846;

// -----------------------------------------------------------------------------
// Hashing: a small integer hash replaces Perlin's permutation table.
// -----------------------------------------------------------------------------
uint nose_hashMix(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

uint noise_hashCell(ivec2 p) {
    uint h = uint(p.x) * 0x9e3779b1u;
    h ^= uint(p.y) * 0x85ebca6bu;
    return nose_hashMix(h);
}

uint noise_hashCell(ivec3 p) {
    uint h = uint(p.x) * 0x9e3779b1u;
    h ^= uint(p.y) * 0x85ebca6bu;
    h ^= uint(p.z) * 0xc2b2ae35u;
    return nose_hashMix(h);
}

float noise_hash01(ivec2 p) {
    return float(noise_hashCell(p) & 0x00ffffffu) * (1.0 / 16777215.0);
}

float noise_hash01(ivec3 p) {
    return float(noise_hashCell(p) & 0x00ffffffu) * (1.0 / 16777215.0);
}

// Fixed gradient sets give better spatial behaviour than per-call trig.
const vec2 NOISE_GRAD2[8] = vec2[8](
    vec2( 1.0,  0.0), vec2(-1.0,  0.0),
    vec2( 0.0,  1.0), vec2( 0.0, -1.0),
    vec2( 0.70710678,  0.70710678), vec2(-0.70710678,  0.70710678),
    vec2( 0.70710678, -0.70710678), vec2(-0.70710678, -0.70710678)
);

const vec3 NOISE_GRAD3[12] = vec3[12](
    vec3( 0.70710678,  0.70710678, 0.0), vec3(-0.70710678,  0.70710678, 0.0),
    vec3( 0.70710678, -0.70710678, 0.0), vec3(-0.70710678, -0.70710678, 0.0),
    vec3( 0.70710678, 0.0,  0.70710678), vec3(-0.70710678, 0.0,  0.70710678),
    vec3( 0.70710678, 0.0, -0.70710678), vec3(-0.70710678, 0.0, -0.70710678),
    vec3(0.0,  0.70710678,  0.70710678), vec3(0.0, -0.70710678,  0.70710678),
    vec3(0.0,  0.70710678, -0.70710678), vec3(0.0, -0.70710678, -0.70710678)
);

vec2 noise_grad2(ivec2 p) {
    return NOISE_GRAD2[int(noise_hashCell(p) & 7u)];
}

vec3 noise_grad3(ivec3 p) {
    return NOISE_GRAD3[int(noise_hashCell(p) % 12u)];
}

// -----------------------------------------------------------------------------
// Fade / interpolation curves.  mode == 0 -> quintic, mode == 1 -> cubic.
// -----------------------------------------------------------------------------
float noise_fade(float t, int mode) {
    if (mode == 0) return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
    return t * t * (3.0 - 2.0 * t);
}

vec2 noise_fade(vec2 t, int mode) {
    return vec2(noise_fade(t.x, mode), noise_fade(t.y, mode));
}

vec3 noise_fade(vec3 t, int mode) {
    return vec3(noise_fade(t.x, mode), noise_fade(t.y, mode), noise_fade(t.z, mode));
}

// -----------------------------------------------------------------------------
// Value noise.  Returns a signed value in roughly [-1, 1].
// -----------------------------------------------------------------------------
float valueNoise(vec2 p, int fadeMode) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = noise_fade(f, fadeMode);

    float a = noise_hash01(ivec2(i));
    float b = noise_hash01(ivec2(i) + ivec2(1, 0));
    float c = noise_hash01(ivec2(i) + ivec2(0, 1));
    float d = noise_hash01(ivec2(i) + ivec2(1, 1));

    float n = mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
    return 2.0 * n - 1.0;
}

float valueNoise(vec3 p, int fadeMode) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = noise_fade(f, fadeMode);

    float n000 = noise_hash01(ivec3(i));
    float n100 = noise_hash01(ivec3(i) + ivec3(1, 0, 0));
    float n010 = noise_hash01(ivec3(i) + ivec3(0, 1, 0));
    float n110 = noise_hash01(ivec3(i) + ivec3(1, 1, 0));
    float n001 = noise_hash01(ivec3(i) + ivec3(0, 0, 1));
    float n101 = noise_hash01(ivec3(i) + ivec3(1, 0, 1));
    float n011 = noise_hash01(ivec3(i) + ivec3(0, 1, 1));
    float n111 = noise_hash01(ivec3(i) + ivec3(1, 1, 1));

    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);
    float nxy0 = mix(nx00, nx10, u.y);
    float nxy1 = mix(nx01, nx11, u.y);

    return 2.0 * mix(nxy0, nxy1, u.z) - 1.0;
}

// -----------------------------------------------------------------------------
// Gradient (Perlin) noise.  Returns a signed value in roughly [-1, 1].
// -----------------------------------------------------------------------------
float gradientNoise(vec2 p, int fadeMode) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = noise_fade(f, fadeMode);

    float a = dot(noise_grad2(ivec2(i)),                     f - vec2(0.0, 0.0));
    float b = dot(noise_grad2(ivec2(i) + ivec2(1, 0)),       f - vec2(1.0, 0.0));
    float c = dot(noise_grad2(ivec2(i) + ivec2(0, 1)),       f - vec2(0.0, 1.0));
    float d = dot(noise_grad2(ivec2(i) + ivec2(1, 1)),       f - vec2(1.0, 1.0));

    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float gradientNoise(vec3 p, int fadeMode) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = noise_fade(f, fadeMode);
    ivec3 ii = ivec3(i);

    float n000 = dot(noise_grad3(ii + ivec3(0, 0, 0)), f - vec3(0.0, 0.0, 0.0));
    float n100 = dot(noise_grad3(ii + ivec3(1, 0, 0)), f - vec3(1.0, 0.0, 0.0));
    float n010 = dot(noise_grad3(ii + ivec3(0, 1, 0)), f - vec3(0.0, 1.0, 0.0));
    float n110 = dot(noise_grad3(ii + ivec3(1, 1, 0)), f - vec3(1.0, 1.0, 0.0));
    float n001 = dot(noise_grad3(ii + ivec3(0, 0, 1)), f - vec3(0.0, 0.0, 1.0));
    float n101 = dot(noise_grad3(ii + ivec3(1, 0, 1)), f - vec3(1.0, 0.0, 1.0));
    float n011 = dot(noise_grad3(ii + ivec3(0, 1, 1)), f - vec3(0.0, 1.0, 1.0));
    float n111 = dot(noise_grad3(ii + ivec3(1, 1, 1)), f - vec3(1.0, 1.0, 1.0));

    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);
    float nxy0 = mix(nx00, nx10, u.y);
    float nxy1 = mix(nx01, nx11, u.y);

    // Scale so the practical range is close to [-1, 1].
    return 1.45 * mix(nxy0, nxy1, u.z);
}

// -----------------------------------------------------------------------------
// Simplex noise, hash based.  Smooth by construction; the fade mode is unused
// but kept in the signature so all base noises share one interface.
// -----------------------------------------------------------------------------
float simplexNoise(vec2 p, int fadeMode) {
    const float F2 = 0.3660254037844386;
    const float G2 = 0.21132486540518713;

    vec2 s = p + vec2(dot(p, vec2(F2)));
    vec2 i = floor(s);
    vec2 t = i - vec2(dot(i, vec2(G2)));
    vec2 x0 = p - t;
    vec2 i1 = (x0.x > x0.y) ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    vec2 x1 = x0 - i1 + vec2(G2);
    vec2 x2 = x0 - 1.0 + 2.0 * vec2(G2);

    ivec2 ii = ivec2(i);
    float n0 = 0.0;
    float n1 = 0.0;
    float n2 = 0.0;

    float t0 = 0.5 - dot(x0, x0);
    if (t0 > 0.0) { t0 *= t0; n0 = t0 * t0 * dot(noise_grad2(ii), x0); }
    float t1 = 0.5 - dot(x1, x1);
    if (t1 > 0.0) { t1 *= t1; n1 = t1 * t1 * dot(noise_grad2(ii + ivec2(i1)), x1); }
    float t2 = 0.5 - dot(x2, x2);
    if (t2 > 0.0) { t2 *= t2; n2 = t2 * t2 * dot(noise_grad2(ii + ivec2(1.0)), x2); }

    return 70.0 * (n0 + n1 + n2);
}

float simplexNoise(vec3 p, int fadeMode) {
    const float F3 = 1.0 / 3.0;
    const float G3 = 1.0 / 6.0;

    vec3 s = floor(p + vec3(dot(p, vec3(F3))));
    vec3 x = p - s + vec3(dot(s, vec3(G3)));
    vec3 i1;
    vec3 i2;

    if (x.x >= x.y) {
        if (x.y >= x.z)      { i1 = vec3(1, 0, 0); i2 = vec3(1, 1, 0); }
        else if (x.x >= x.z) { i1 = vec3(1, 0, 0); i2 = vec3(1, 0, 1); }
        else                 { i1 = vec3(0, 0, 1); i2 = vec3(1, 0, 1); }
    } else {
        if (x.y < x.z)       { i1 = vec3(0, 0, 1); i2 = vec3(0, 1, 1); }
        else if (x.x < x.z)  { i1 = vec3(0, 1, 0); i2 = vec3(0, 1, 1); }
        else                 { i1 = vec3(0, 1, 0); i2 = vec3(1, 1, 0); }
    }

    vec3 x1 = x - i1 + vec3(G3);
    vec3 x2 = x - i2 + 2.0 * vec3(G3);
    vec3 x3 = x - 1.0 + 3.0 * vec3(G3);

    ivec3 ii = ivec3(s);
    float n0 = 0.0;
    float n1 = 0.0;
    float n2 = 0.0;
    float n3 = 0.0;

    float t0 = 0.6 - dot(x, x);
    if (t0 > 0.0) { t0 *= t0; n0 = t0 * t0 * dot(noise_grad3(ii), x); }
    float t1 = 0.6 - dot(x1, x1);
    if (t1 > 0.0) { t1 *= t1; n1 = t1 * t1 * dot(noise_grad3(ii + ivec3(i1)), x1); }
    float t2 = 0.6 - dot(x2, x2);
    if (t2 > 0.0) { t2 *= t2; n2 = t2 * t2 * dot(noise_grad3(ii + ivec3(i2)), x2); }
    float t3 = 0.6 - dot(x3, x3);
    if (t3 > 0.0) { t3 *= t3; n3 = t3 * t3 * dot(noise_grad3(ii + ivec3(1.0)), x3); }

    return 32.0 * (n0 + n1 + n2 + n3);
}

// type: 0 = value, 1 = Perlin gradient, 2 = simplex.
float baseNoise(vec2 p, int type, int fadeMode) {
    if (type == 0) return valueNoise(p, fadeMode);
    if (type == 1) return gradientNoise(p, fadeMode);
    return simplexNoise(p, fadeMode);
}

float baseNoise(vec3 p, int type, int fadeMode) {
    if (type == 0) return valueNoise(p, fadeMode);
    if (type == 1) return gradientNoise(p, fadeMode);
    return simplexNoise(p, fadeMode);
}

// -----------------------------------------------------------------------------
// Fractal sums: fBm (signed) and turbulence (absolute values).
// -----------------------------------------------------------------------------
float amplitudeSum(int octaves, float persistence) {
    int n = clamp(octaves, 1, NOISE_MAX_OCTAVES);
    float sum = 0.0;
    float amp = 1.0;
    for (int i = 0; i < NOISE_MAX_OCTAVES; ++i) {
        if (i >= n) break;
        sum += amp;
        amp *= persistence;
    }
    return max(sum, 1e-6);
}

float fbmRaw(vec2 p, int octaves, float persistence, float lacunarity, int type, int fadeMode) {
    int n = clamp(octaves, 1, NOISE_MAX_OCTAVES);
    float sum = 0.0;
    float amp = 1.0;
    for (int i = 0; i < NOISE_MAX_OCTAVES; ++i) {
        if (i >= n) break;
        sum += amp * baseNoise(p, type, fadeMode);
        p *= lacunarity;
        amp *= persistence;
    }
    return sum;
}

float fbmRaw(vec3 p, int octaves, float persistence, float lacunarity, int type, int fadeMode) {
    int n = clamp(octaves, 1, NOISE_MAX_OCTAVES);
    float sum = 0.0;
    float amp = 1.0;
    for (int i = 0; i < NOISE_MAX_OCTAVES; ++i) {
        if (i >= n) break;
        sum += amp * baseNoise(p, type, fadeMode);
        p *= lacunarity;
        amp *= persistence;
    }
    return sum;
}

float fbm(vec2 p, int octaves, float persistence, float lacunarity, int type, int fadeMode) {
    return fbmRaw(p, octaves, persistence, lacunarity, type, fadeMode) /
           amplitudeSum(octaves, persistence);
}

float fbm(vec3 p, int octaves, float persistence, float lacunarity, int type, int fadeMode) {
    return fbmRaw(p, octaves, persistence, lacunarity, type, fadeMode) /
           amplitudeSum(octaves, persistence);
}

float turbulenceRaw(vec2 p, int octaves, float persistence, float lacunarity, int type, int fadeMode) {
    int n = clamp(octaves, 1, NOISE_MAX_OCTAVES);
    float sum = 0.0;
    float amp = 1.0;
    for (int i = 0; i < NOISE_MAX_OCTAVES; ++i) {
        if (i >= n) break;
        sum += amp * abs(baseNoise(p, type, fadeMode));
        p *= lacunarity;
        amp *= persistence;
    }
    return sum;
}

float turbulenceRaw(vec3 p, int octaves, float persistence, float lacunarity, int type, int fadeMode) {
    int n = clamp(octaves, 1, NOISE_MAX_OCTAVES);
    float sum = 0.0;
    float amp = 1.0;
    for (int i = 0; i < NOISE_MAX_OCTAVES; ++i) {
        if (i >= n) break;
        sum += amp * abs(baseNoise(p, type, fadeMode));
        p *= lacunarity;
        amp *= persistence;
    }
    return sum;
}

float turbulence(vec2 p, int octaves, float persistence, float lacunarity, int type, int fadeMode) {
    return turbulenceRaw(p, octaves, persistence, lacunarity, type, fadeMode) /
           amplitudeSum(octaves, persistence);
}

float turbulence(vec3 p, int octaves, float persistence, float lacunarity, int type, int fadeMode) {
    return turbulenceRaw(p, octaves, persistence, lacunarity, type, fadeMode) /
           amplitudeSum(octaves, persistence);
}

// -----------------------------------------------------------------------------
// Domain warping: f(p + w(p)), with w an fBm vector field.
// -----------------------------------------------------------------------------
vec2 domainWarp(vec2 p, int octaves, float persistence, float lacunarity,
                int type, int fadeMode, float strength) {
    vec2 q = vec2(
        fbm(p + vec2(0.0, 0.0), octaves, persistence, lacunarity, type, fadeMode),
        fbm(p + vec2(5.2, 1.3), octaves, persistence, lacunarity, type, fadeMode)
    );
    return p + strength * q;
}

vec3 domainWarp(vec3 p, int octaves, float persistence, float lacunarity,
                int type, int fadeMode, float strength) {
    vec3 q = vec3(
        fbm(p + vec3(0.0, 0.0, 0.0), octaves, persistence, lacunarity, type, fadeMode),
        fbm(p + vec3(5.2, 1.3, 7.4), octaves, persistence, lacunarity, type, fadeMode),
        fbm(p + vec3(9.1, 3.7, 2.8), octaves, persistence, lacunarity, type, fadeMode)
    );
    return p + strength * q;
}

// -----------------------------------------------------------------------------
// Finite-difference surface gradient used for bump mapping.  The returned
// normal is the geometric normal perturbed by the part of the height gradient
// lying in the tangent plane.
// -----------------------------------------------------------------------------
vec3 bumpNormal(vec3 p, vec3 n, float eps, float strength,
                int octaves, float persistence, float lacunarity,
                int type, int fadeMode) {
    float hx = fbm(p + vec3(eps, 0.0, 0.0), octaves, persistence, lacunarity, type, fadeMode)
             - fbm(p - vec3(eps, 0.0, 0.0), octaves, persistence, lacunarity, type, fadeMode);
    float hy = fbm(p + vec3(0.0, eps, 0.0), octaves, persistence, lacunarity, type, fadeMode)
             - fbm(p - vec3(0.0, eps, 0.0), octaves, persistence, lacunarity, type, fadeMode);
    float hz = fbm(p + vec3(0.0, 0.0, eps), octaves, persistence, lacunarity, type, fadeMode)
             - fbm(p - vec3(0.0, 0.0, eps), octaves, persistence, lacunarity, type, fadeMode);

    vec3 grad = vec3(hx, hy, hz) / (2.0 * eps);
    grad -= n * dot(grad, n);
    return normalize(n - strength * grad);
}

float fbmGradientMagnitude(vec2 p, float eps, int octaves, float persistence,
                           float lacunarity, int type, int fadeMode) {
    float hx = fbm(p + vec2(eps, 0.0), octaves, persistence, lacunarity, type, fadeMode)
             - fbm(p - vec2(eps, 0.0), octaves, persistence, lacunarity, type, fadeMode);
    float hy = fbm(p + vec2(0.0, eps), octaves, persistence, lacunarity, type, fadeMode)
             - fbm(p - vec2(0.0, eps), octaves, persistence, lacunarity, type, fadeMode);
    return length(vec2(hx, hy)) / (2.0 * eps);
}

#endif // PROCEDURAL_NOISE_GLSL
