#version 330 core

#include "noise.glsl"

in vec3 fObjPos;
in vec3 fWorldPos;
in vec3 fNormal;
in vec2 fUV;
in float fHeight;
in float fSlope;
in float fTime;

out vec4 outColor;

uniform vec3  uCameraPos;
uniform vec3  uLightDir;
uniform vec3  uLightColor;
uniform vec3  uAmbientColor;
uniform float uShininess;
uniform float uWaterLevel;
uniform int   uNoiseType;
uniform int   uFadeMode;
uniform vec3  uSkyColor;

vec3 terrainPalette(float h, float slope) {
    vec3 water = vec3(0.035, 0.17, 0.30);
    vec3 sand  = vec3(0.70, 0.64, 0.44);
    vec3 grass = vec3(0.13, 0.36, 0.10);
    vec3 dry   = vec3(0.34, 0.38, 0.14);
    vec3 rock  = vec3(0.34, 0.31, 0.28);
    vec3 snow  = vec3(0.93, 0.95, 0.99);

    float steepness = 1.0 - slope;

    vec3 c = grass;
    c = mix(c, dry, smoothstep(0.55, 0.78, h));
    c = mix(c, rock, smoothstep(0.45, 0.82, steepness));
    // Snow line moved up: only the highest flat peaks get snow.
    c = mix(c, snow, smoothstep(0.88, 1.05, h) * smoothstep(0.40, 0.80, slope));
    c = mix(sand, c, smoothstep(uWaterLevel, uWaterLevel + 0.07, h));
    c = mix(water, c, smoothstep(uWaterLevel - 0.003, uWaterLevel + 0.003, h));
    return c;
}

void main() {
    vec3 N = normalize(fNormal);
    bool underwater = fHeight < uWaterLevel;

    // Water reads better with a flatter, animated surface and stronger specular.
    if (underwater) {
        float ripple = fbm(vec2(fObjPos.x, fObjPos.z) * 2.4 + vec2(fTime * 0.15),
                           4, 0.5, 2.0, uNoiseType, uFadeMode);
        N = normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.82) +
                      vec3(0.035 * dFdx(ripple), 0.0, 0.035 * dFdy(ripple)));
    }

    vec3 baseColor = terrainPalette(fHeight, fSlope);

    vec3 L = normalize(-uLightDir);
    vec3 V = normalize(uCameraPos - fWorldPos);
    vec3 H = normalize(L + V);
    float ndl = max(dot(N, L), 0.0);
    float spec = pow(max(dot(N, H), 0.0), underwater ? 96.0 : max(uShininess, 1.0));

    vec3 color = baseColor * (uAmbientColor + uLightColor * ndl);
    color += uLightColor * spec * (underwater ? 0.85 : 0.10);

    // Atmospheric perspective.
    float dist = length(uCameraPos - fWorldPos);
    float fog = smoothstep(25.0, 52.0, dist);
    color = mix(color, uSkyColor, 0.55 * fog);

    color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
    outColor = vec4(color, 1.0);
}
