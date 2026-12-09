// -----------------------------------------------------------------------------
// Procedural Noise and Textures -- CG_04, Team 11.
//
// Interactive OpenGL demo and experiment harness for Perlin's "An Image
// Synthesizer" project.  Press 1..4 to switch demos:
//   1  material gallery (marble, wood, clouds, stone, brick + bump)
//   2  fBm terrain (displaced grid, finite-difference normals, height/slope colour)
//   3  noise lab (raw noise, fBm, turbulence, domain warping, derivatives)
//   4  bump mapping and animation showcase
// -----------------------------------------------------------------------------

#include "experiment.h"
#include "mesh.h"
#include "utils.h"

#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr float kPi = 3.14159265358979323846f;

// -----------------------------------------------------------------------------
// Application state
// -----------------------------------------------------------------------------
struct AppState {
    int demo = 0;                 // 0 gallery, 1 terrain, 2 lab, 3 bump
    bool animate = true;
    float time = 0.0f;

    int noiseType = 1;            // 0 value, 1 Perlin, 2 simplex
    int fadeMode = 0;             // 0 quintic, 1 cubic
    int octaves = 6;
    float persistence = 0.5f;
    float lacunarity = 2.0f;
    float frequency = 3.5f;
    float warpStrength = 0.0f;

    int material = 3;             // used by the bump demo
    bool bumpEnabled = true;
    float bumpStrength = 0.22f;
    bool debugNormals = false;

    float ambient = 0.22f;
    float shininess = 48.0f;

    float terrainHeight = 3.2f;
    float waterLevel = 0.28f;
    float terrainSize = 24.0f;

    // ShaderToy-reference terrain FBM weights (6 layers)
    float terrainOpt[6] = {0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f};
    int terrainFbmLayers = 6;

    // Trees
    bool showTrees = true;
    float treeDensity = 0.45f;    // forest mask threshold (higher = fewer trees)
    float treeSpacing = 3.0f;
    float treeScale = 1.0f;
    float treeNoiseScale = 0.25f; // forest mask noise frequency
    int treeFbmLayers = 3;
    float treeFbmStrength = 0.35f; // extra FBM-driven size/height variation

    int labMode = 1;              // 0 raw, 1 fBm, 2 turbulence, 3 warp, 4 gradient, 5 colour
    float viewScale = 2.0f;
    bool rotateObjects = true;

    bool screenshotRequested = false;
};

struct OrbitCamera {
    float yaw = 35.0f;
    float pitch = 14.0f;
    float distance = 9.0f;
    glm::vec3 target = glm::vec3(0.0f);

    glm::vec3 position() const {
        float yawRad = glm::radians(yaw);
        float pitchRad = glm::radians(pitch);
        float cp = std::cos(pitchRad);
        return target + distance * glm::vec3(cp * std::cos(yawRad),
                                             std::sin(pitchRad),
                                             cp * std::sin(yawRad));
    }

    glm::mat4 view() const {
        return glm::lookAt(position(), target, glm::vec3(0.0f, 1.0f, 0.0f));
    }

    glm::mat4 projection(float aspect) const {
        return glm::perspective(glm::radians(45.0f), aspect, 0.05f, 250.0f);
    }

    void resetForDemo(int demo) {
        if (demo == 0) {
            yaw = 35.0f; pitch = 14.0f; distance = 9.2f;
            target = glm::vec3(0.0f, 0.0f, 0.0f);
        } else if (demo == 1) {
            yaw = 42.0f; pitch = 24.0f; distance = 31.0f;
            target = glm::vec3(0.0f, 1.1f, 0.0f);
        } else if (demo == 2) {
            yaw = 0.0f; pitch = 0.0f; distance = 1.0f;
            target = glm::vec3(0.0f);
        } else {
            yaw = 28.0f; pitch = 12.0f; distance = 6.4f;
            target = glm::vec3(0.0f, 0.0f, 0.0f);
        }
    }

    void update(const ImGuiIO& io, bool mouseAvailable) {
        if (!mouseAvailable || ImGui::GetIO().WantCaptureMouse) return;

        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            yaw += io.MouseDelta.x * 0.35f;
            pitch -= io.MouseDelta.y * 0.35f;
            pitch = std::clamp(pitch, -85.0f, 85.0f);
        }

        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
            glm::vec3 forward = glm::normalize(target - position());
            glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0, 1, 0)));
            glm::vec3 up = glm::normalize(glm::cross(right, forward));
            float scale = distance * 0.0018f;
            target += (-io.MouseDelta.x * scale) * right;
            target += (io.MouseDelta.y * scale) * up;
        }

        if (io.MouseWheel != 0.0f) {
            distance *= std::exp(-io.MouseWheel * 0.12f);
            distance = std::clamp(distance, 1.5f, 120.0f);
        }
    }
};

// -----------------------------------------------------------------------------
// Small uniform helpers
// -----------------------------------------------------------------------------
void setInt(GLuint program, const char* name, int value) {
    glUniform1i(glGetUniformLocation(program, name), value);
}

void setFloat(GLuint program, const char* name, float value) {
    glUniform1f(glGetUniformLocation(program, name), value);
}

void setVec3(GLuint program, const char* name, const glm::vec3& value) {
    glUniform3fv(glGetUniformLocation(program, name), 1, glm::value_ptr(value));
}

void setMat4(GLuint program, const char* name, const glm::mat4& value) {
    glUniformMatrix4fv(glGetUniformLocation(program, name), 1, GL_FALSE,
                       glm::value_ptr(value));
}

void setNoiseUniforms(GLuint program, const AppState& state, float time) {
    setInt(program, "uNoiseType", state.noiseType);
    setInt(program, "uFadeMode", state.fadeMode);
    setInt(program, "uOctaves", state.octaves);
    setFloat(program, "uPersistence", state.persistence);
    setFloat(program, "uLacunarity", state.lacunarity);
    setFloat(program, "uFrequency", state.frequency);
    setFloat(program, "uWarpStrength", state.warpStrength);
    setFloat(program, "uTime", time);
    setInt(program, "uAnimate", state.animate ? 1 : 0);
}

void setLightingUniforms(GLuint program, const AppState& state,
                         const OrbitCamera& camera) {
    setVec3(program, "uCameraPos", camera.position());
    setVec3(program, "uLightDir", glm::normalize(glm::vec3(0.45f, -1.0f, -0.55f)));
    setVec3(program, "uLightColor", glm::vec3(1.00f, 0.98f, 0.93f));
    setVec3(program, "uAmbientColor", glm::vec3(state.ambient));
    setFloat(program, "uShininess", state.shininess);
}

void setSceneUniforms(GLuint program, const AppState& state,
                      const OrbitCamera& camera, float time,
                      const glm::mat4& view, const glm::mat4& projection) {
    setMat4(program, "uView", view);
    setMat4(program, "uProjection", projection);
    setNoiseUniforms(program, state, time);
    setLightingUniforms(program, state, camera);
    setInt(program, "uBumpEnabled", state.bumpEnabled ? 1 : 0);
    setFloat(program, "uBumpStrength", state.bumpStrength);
    setInt(program, "uDebugNormals", state.debugNormals ? 1 : 0);
}

void setTerrainUniforms(GLuint program, const AppState& state,
                        const OrbitCamera& camera, float time,
                        const glm::mat4& view, const glm::mat4& projection) {
    setMat4(program, "uView", view);
    setMat4(program, "uProjection", projection);
    setMat4(program, "uModel", glm::mat4(1.0f));
    setNoiseUniforms(program, state, time);
    setLightingUniforms(program, state, camera);
    setFloat(program, "uTerrainHeight", state.terrainHeight);
    setFloat(program, "uTerrainSize", state.terrainSize);
    setFloat(program, "uWaterLevel", state.waterLevel);
    setVec3(program, "uSkyColor", glm::vec3(0.55f, 0.68f, 0.82f));

    // ShaderToy-reference FBM weights
    GLint loc = glGetUniformLocation(program, "uTerrainOpt");
    if (loc >= 0) glUniform1fv(loc, 6, state.terrainOpt);
    setInt(program, "uTerrainFbmLayers", state.terrainFbmLayers);
}

// -----------------------------------------------------------------------------
// CPU port of ShaderToy reference terrain noise (for tree placement)
// -----------------------------------------------------------------------------
static inline float hash11(float x) {
    uint32_t bits = 0;
    std::memcpy(&bits, &x, sizeof(float));
    uint32_t rng_state = bits;
    rng_state = rng_state * 747796405u + 2891336453u;
    uint32_t word = ((rng_state >> ((rng_state >> 28u) + 4u)) ^ rng_state) * 277803737u;
    uint32_t h = (word >> 22u) ^ word;
    return static_cast<float>(h) / 4294967296.0f;
}

static inline float hash12(glm::vec2 p) {
    return glm::fract(16.0f * hash11(p.x) + 16.0f * hash11(p.y));
}

static inline float valueNoise2D(glm::vec2 inp) {
    glm::vec2 i = glm::floor(inp);
    glm::vec2 f = glm::fract(inp);
    glm::vec2 u = f * f * (3.0f - 2.0f * f);
    float a = hash12(glm::vec2(i.x, i.y));
    float b = hash12(glm::vec2(i.x + 1.0f, i.y));
    float c = hash12(glm::vec2(i.x, i.y + 1.0f));
    float d = hash12(glm::vec2(i.x + 1.0f, i.y + 1.0f));
    return glm::mix(glm::mix(a, b, u.x), glm::mix(c, d, u.x), u.y);
}

static inline float fbm2D(glm::vec2 p, int octaves, float persistence, float lacunarity) {
    float sum = 0.0f;
    float amp = 1.0f;
    float ampSum = 0.0f;
    int n = std::max(1, std::min(octaves, 8));
    for (int i = 0; i < n; ++i) {
        sum += amp * valueNoise2D(p);
        ampSum += amp;
        p *= lacunarity;
        amp *= persistence;
    }
    return (ampSum > 0.0f) ? (sum / ampSum) : 0.0f;
}

static inline float getTerrainHeightCPU(glm::vec2 xz, int lod, const float terrainOpt[6]) {
    float G = std::exp2(-1.75f);
    float f = 0.015625f;
    float a = 12.0f;
    float t = 0.0f;
    glm::mat2 rot(-0.439939f, 0.898027f, -0.898027f, -0.439939f); // columns
    for (int i = 0; i < lod && i < 6; ++i) {
        xz = rot * xz;
        t += terrainOpt[i] * a * valueNoise2D(f * xz);
        f *= 4.0f;
        a *= G;
    }
    return t;
}

// -----------------------------------------------------------------------------
// Demo rendering
// -----------------------------------------------------------------------------
void drawObject(GLuint program, const Mesh& mesh, const glm::mat4& model,
                int material) {
    setMat4(program, "uModel", model);
    setInt(program, "uMaterial", material);
    mesh.draw();
}

void renderGallery(GLuint program, const Mesh& sphere, const Mesh& cube,
                   const Mesh& plane, const AppState& state, float time,
                   const OrbitCamera& camera, float aspect) {
    glEnable(GL_DEPTH_TEST);
    glm::mat4 view = camera.view();
    glm::mat4 projection = camera.projection(aspect);
    setSceneUniforms(program, state, camera, time, view, projection);

    // Ground.
    glDisable(GL_CULL_FACE);
    drawObject(program, plane,
               glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -1.42f, 0.0f)),
               5);

    // Brick backdrop, using the ported brick_texture() material.  The plane
    // is rotated upright and scaled non-uniformly to form a wall.
    glm::mat4 wallModel = glm::translate(glm::mat4(1.0f),
                                         glm::vec3(0.0f, 0.65f, -4.2f));
    wallModel = glm::rotate(wallModel, glm::radians(90.0f),
                            glm::vec3(1.0f, 0.0f, 0.0f));
    wallModel = glm::scale(wallModel, glm::vec3(0.28f, 1.0f, 0.14f));
    drawObject(program, plane, wallModel, 6);

    // Three material spheres: marble, wood, clouds.
    const int materials[3] = {0, 1, 2};
    const float xs[3] = {-2.9f, 0.0f, 2.9f};
    for (int i = 0; i < 3; ++i) {
        glm::mat4 model = glm::translate(glm::mat4(1.0f),
                                         glm::vec3(xs[i], 0.0f, 0.0f));
        if (state.rotateObjects && i == 2) {
            model = glm::rotate(model, time * 0.16f, glm::vec3(0.0f, 1.0f, 0.0f));
        }
        model = glm::scale(model, glm::vec3(1.30f));
        drawObject(program, sphere, model, materials[i]);
    }

    // A stone cube with strong bump relief.
    glm::mat4 cubeModel = glm::translate(glm::mat4(1.0f),
                                         glm::vec3(0.0f, -0.82f, 2.15f));
    cubeModel = glm::rotate(cubeModel, glm::radians(22.0f),
                            glm::vec3(0.0f, 1.0f, 0.0f));
    cubeModel = glm::rotate(cubeModel, glm::radians(-9.0f),
                            glm::vec3(1.0f, 0.0f, 0.0f));
    cubeModel = glm::scale(cubeModel, glm::vec3(0.60f));
    drawObject(program, cube, cubeModel, 3);
}

void renderBumpDemo(GLuint program, const Mesh& sphere, const Mesh& plane,
                    const AppState& state, float time,
                    const OrbitCamera& camera, float aspect) {
    glEnable(GL_DEPTH_TEST);
    glm::mat4 view = camera.view();
    glm::mat4 projection = camera.projection(aspect);
    setSceneUniforms(program, state, camera, time, view, projection);

    drawObject(program, plane,
               glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -1.75f, 0.0f)),
               5);

    glm::mat4 model = glm::mat4(1.0f);
    if (state.rotateObjects) {
        model = glm::rotate(model, time * 0.10f, glm::vec3(0.0f, 1.0f, 0.0f));
    }
    model = glm::scale(model, glm::vec3(1.62f));
    drawObject(program, sphere, model, state.material);
}

void renderTerrain(GLuint program, const Mesh& terrain, const AppState& state,
                   float time, const OrbitCamera& camera, float aspect) {
    glEnable(GL_DEPTH_TEST);
    glm::mat4 view = camera.view();
    glm::mat4 projection = camera.projection(aspect);
    setTerrainUniforms(program, state, camera, time, view, projection);
    terrain.draw();
}

void renderTrees(GLuint program, const Mesh& cube, const Mesh& sphere,
                 const AppState& state, float time,
                 const OrbitCamera& camera, float aspect) {
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glm::mat4 view = camera.view();
    glm::mat4 projection = camera.projection(aspect);
    setSceneUniforms(program, state, camera, time, view, projection);

    float spacing = std::max(1.0f, state.treeSpacing);
    float halfSize = state.terrainSize * 0.5f;
    int minId = static_cast<int>(std::floor((-halfSize) / spacing)) - 1;
    int maxId = static_cast<int>(std::ceil((halfSize) / spacing)) + 1;

    for (int ix = minId; ix <= maxId; ++ix) {
        for (int iz = minId; iz <= maxId; ++iz) {
            glm::vec2 id(static_cast<float>(ix), static_cast<float>(iz));

            // Forest mask based on FBM noise (same value-noise family as terrain).
            float forestMask = fbm2D(id * state.treeNoiseScale, state.treeFbmLayers, 0.5f, 2.0f);
            if (forestMask < state.treeDensity) continue;

            // Skip a small clearing near center.
            float lmid = glm::length(id);
            if (lmid < 1.5f) continue;

            float hsh = hash12(id);
            glm::vec2 offset(hash11(hsh), hash11(hsh * 1.3f));
            offset = offset * spacing * 0.8f - (spacing * 0.4f);

            glm::vec2 treeXZ = (id * spacing) + (spacing * 0.5f) + offset;
            if (std::abs(treeXZ.x) > halfSize - 0.5f || std::abs(treeXZ.y) > halfSize - 0.5f) continue;

            float baseH = getTerrainHeightCPU(treeXZ * 3.0f, std::max(1, state.terrainFbmLayers), state.terrainOpt);
            float terrainY = (baseH / 16.0f) * state.terrainHeight;

            float waterH = state.waterLevel * state.terrainHeight;
            if (terrainY < waterH + 0.05f) continue;

            // Tree FBM variation (user-controlled).
            float tNoise = fbm2D(treeXZ * 0.15f, state.treeFbmLayers, 0.55f, 2.1f);
            float vary = 1.0f + state.treeFbmStrength * (tNoise - 0.5f) * 2.0f;

            float trunkH = (0.9f + 0.7f * hsh) * state.treeScale * vary;
            float trunkR = (0.06f + 0.025f * hsh) * state.treeScale;
            float canopyR = (0.45f + 0.25f * hsh) * state.treeScale * (0.85f + 0.3f * vary);
            float canopyH = (0.55f + 0.25f * hsh) * state.treeScale * (0.85f + 0.3f * vary);

            // Trunk
            glm::mat4 trunk = glm::translate(glm::mat4(1.0f),
                                             glm::vec3(treeXZ.x, terrainY + trunkH * 0.5f, treeXZ.y));
            trunk = glm::scale(trunk, glm::vec3(trunkR, trunkH * 0.5f, trunkR));
            drawObject(program, cube, trunk, 7);

            // Canopy: a few overlapping blobs to read as a tree.
            glm::vec3 canopyBase(treeXZ.x, terrainY + trunkH + canopyH * 0.45f, treeXZ.y);
            glm::mat4 c1 = glm::translate(glm::mat4(1.0f), canopyBase);
            c1 = glm::scale(c1, glm::vec3(canopyR, canopyH, canopyR));
            drawObject(program, sphere, c1, 8);

            glm::mat4 c2 = glm::translate(glm::mat4(1.0f), canopyBase + glm::vec3(0.18f * canopyR, 0.25f * canopyH, -0.1f * canopyR));
            c2 = glm::scale(c2, glm::vec3(canopyR * 0.75f, canopyH * 0.75f, canopyR * 0.75f));
            drawObject(program, sphere, c2, 8);

            glm::mat4 c3 = glm::translate(glm::mat4(1.0f), canopyBase + glm::vec3(-0.2f * canopyR, 0.15f * canopyH, 0.15f * canopyR));
            c3 = glm::scale(c3, glm::vec3(canopyR * 0.7f, canopyH * 0.7f, canopyR * 0.7f));
            drawObject(program, sphere, c3, 8);
        }
    }
}

void renderNoiseLab(GLuint program, GLuint screenVao, const AppState& state,
                    float time, float aspect) {
    glDisable(GL_DEPTH_TEST);
    glUseProgram(program);
    setNoiseUniforms(program, state, time);
    setInt(program, "uViewMode", state.labMode);
    setFloat(program, "uViewScale", state.viewScale);
    setFloat(program, "uAspect", aspect);
    setInt(program, "uRawOutput", 0);
    setFloat(program, "uReferenceScale", 1.0f);

    glBindVertexArray(screenVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
}

std::string timestampName(const char* prefix) {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::ostringstream ss;
    ss << prefix << "_" << std::put_time(&tm, "%Y%m%d_%H%M%S") << ".ppm";
    return ss.str();
}

bool captureFramebuffer(const std::string& path, int width, int height) {
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    return savePPM(path, width, height, pixels.data(), true);
}

void saveScreenshot(int width, int height) {
    std::filesystem::create_directories("screenshots");
    std::string path = "screenshots/" + timestampName("demo");
    if (captureFramebuffer(path, width, height)) {
        std::cout << "Saved screenshot: " << path << std::endl;
    }
}

// -----------------------------------------------------------------------------
// Command-line handling (headless experiment sweeps)
// -----------------------------------------------------------------------------
struct CliOptions {
    bool experiment = false;
    bool visible = false;
    bool showHelp = false;
    int width = 1280;
    int height = 800;
    int demo = -1;
    int renderFrames = 2;
    std::string screenshotPath;
    ExperimentSettings experimentSettings;
};

std::vector<int> parseIntList(const std::string& text) {
    std::vector<int> values;
    std::string normalized = text;
    std::replace(normalized.begin(), normalized.end(), ',', ' ');
    std::istringstream ss(normalized);
    int value = 0;
    while (ss >> value) values.push_back(value);
    return values;
}

std::vector<float> parseFloatList(const std::string& text) {
    std::vector<float> values;
    std::string normalized = text;
    std::replace(normalized.begin(), normalized.end(), ',', ' ');
    std::istringstream ss(normalized);
    float value = 0.0f;
    while (ss >> value) values.push_back(value);
    return values;
}

CliOptions parseArgs(int argc, char** argv) {
    CliOptions options;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto next = [&](const char* missing) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << missing << std::endl;
                std::exit(1);
            }
            return argv[++i];
        };

        if (arg == "--help" || arg == "-h") {
            options.showHelp = true;
        } else if (arg == "--experiment") {
            options.experiment = true;
            options.experimentSettings.outputDir = next("--experiment");
            options.experimentSettings.maxOctaves = 12;
        } else if (arg == "--visible") {
            options.visible = true;
        } else if (arg == "--width") {
            options.width = std::max(320, std::stoi(next("--width")));
        } else if (arg == "--height") {
            options.height = std::max(240, std::stoi(next("--height")));
        } else if (arg == "--demo") {
            options.demo = std::clamp(std::stoi(next("--demo")), 1, 4) - 1;
        } else if (arg == "--screenshot") {
            options.screenshotPath = next("--screenshot");
        } else if (arg == "--render-frames") {
            options.renderFrames = std::max(1, std::stoi(next("--render-frames")));
        } else if (arg == "--resolution") {
            options.experimentSettings.resolution =
                std::max(16, std::stoi(next("--resolution")));
        } else if (arg == "--frames") {
            options.experimentSettings.frames =
                std::max(1, std::stoi(next("--frames")));
        } else if (arg == "--warmup") {
            options.experimentSettings.warmup =
                std::max(0, std::stoi(next("--warmup")));
        } else if (arg == "--max-octaves") {
            options.experimentSettings.maxOctaves =
                std::clamp(std::stoi(next("--max-octaves")), 1, 12);
        } else if (arg == "--types") {
            options.experimentSettings.types = parseIntList(next("--types"));
        } else if (arg == "--persistences") {
            options.experimentSettings.persistences =
                parseFloatList(next("--persistences"));
        } else if (arg == "--frequencies") {
            options.experimentSettings.frequencies =
                parseFloatList(next("--frequencies"));
        } else if (arg == "--fades") {
            options.experimentSettings.fades = parseIntList(next("--fades"));
        } else {
            std::cerr << "Unknown argument: " << arg << std::endl;
            options.showHelp = true;
        }
    }
    return options;
}

void printHelp() {
    std::cout
        << "Procedural Noise and Textures - Team 11\n\n"
        << "Interactive mode:\n"
        << "  ./Project\n"
        << "  Keys 1..4 switch demos; B toggles bump; Space pauses animation; R resets camera.\n\n"
        << "Headless experiment sweep:\n"
        << "  ./Project --experiment experiments/run [options]\n"
        << "Options:\n"
        << "  --resolution N        image size (default 512)\n"
        << "  --frames N            timed frames per configuration (default 20)\n"
        << "  --warmup N            warm-up frames (default 3)\n"
        << "  --max-octaves N       reference octave count (default 12)\n"
        << "  --types a,b,c         base noise: 0=value 1=Perlin 2=simplex\n"
        << "  --persistences a,b    persistence values (default 0.3,0.5,0.7)\n"
        << "  --frequencies a,b     base frequencies (default 2,4,8)\n"
        << "  --fades a,b           fade curve: 0=quintic 1=cubic\n"
        << "  --width/--height N    window size (default 1280x800)\n"
        << "  --visible             show the window during a sweep\n\n"
        << "Single-demo capture:\n"
        << "  ./Project --demo N --screenshot out.ppm [--width W --height H]\n\n"
        << "Analysis tool:\n"
        << "  ./noise_analysis --batch experiments/run\n"
        << "  ./noise_analysis image.ppm --radial radial.csv --angular angular.csv\n";
}

} // namespace

int main(int argc, char** argv) {
    CliOptions cli = parseArgs(argc, argv);
    if (cli.showHelp) {
        printHelp();
        return 0;
    }

    GLFWwindow* window = setupWindow(cli.width, cli.height,
                                     cli.experiment ? cli.visible : true);
    if (!window) return 1;

    GLuint sceneProgram = createProgram("./shaders/scene.vert", "./shaders/scene.frag");
    GLuint terrainProgram = createProgram("./shaders/terrain.vert", "./shaders/terrain.frag");
    GLuint screenProgram = createProgram("./shaders/screen.vert", "./shaders/screen.frag");
    if (!sceneProgram || !terrainProgram || !screenProgram) {
        std::cerr << "Shader compilation failed." << std::endl;
        cleanup(window);
        return 1;
    }

    GLuint screenVao = 0;
    glGenVertexArrays(1, &screenVao);

    // -------------------------------------------------------------------------
    // Headless experiment mode
    // -------------------------------------------------------------------------
    if (cli.experiment) {
        ExperimentRunner experiment;
        if (!experiment.start(screenProgram, cli.experimentSettings)) {
            std::cerr << experiment.status() << std::endl;
            cleanup(window);
            return 1;
        }

        std::cout << "Running experiment: " << experiment.total()
                  << " configurations" << std::endl;
        int lastPrinted = -1;
        while (experiment.running()) {
            experiment.step();
            int done = experiment.completed();
            if (done == experiment.total() || done % 12 == 0) {
                if (done != lastPrinted) {
                    std::cout << "  " << done << "/" << experiment.total()
                              << "  " << experiment.status() << std::endl;
                    lastPrinted = done;
                }
            }
            glfwPollEvents();
        }
        std::cout << experiment.status() << std::endl;
        experiment.shutdown();

        glDeleteVertexArrays(1, &screenVao);
        cleanup(window);
        return 0;
    }

    // -------------------------------------------------------------------------
    // Interactive mode
    // -------------------------------------------------------------------------
    Mesh sphere = createSphere(1.0f, 72, 108);
    Mesh cube = createCube(1.0f);
    Mesh plane = createPlane(45.0f, 1);
    Mesh terrain = createTerrainGrid(24.0f, 256);

    AppState state;
    OrbitCamera camera;
    camera.resetForDemo(state.demo);

    ExperimentSettings experimentSettings;
    char outputDirBuffer[256] = "experiments/run";
    ExperimentRunner experiment;

    ImVec4 clearColor(0.055f, 0.060f, 0.075f, 1.0f);

    auto renderScene = [&](int displayWidth, int displayHeight) -> bool {
        if (displayHeight <= 0) return false;
        float aspect = static_cast<float>(displayWidth) /
                       static_cast<float>(displayHeight);

        glViewport(0, 0, displayWidth, displayHeight);

        if (state.demo == 1) {
            clearColor = ImVec4(0.55f, 0.68f, 0.82f, 1.0f);
        } else if (state.demo == 2) {
            clearColor = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
        } else {
            clearColor = ImVec4(0.055f, 0.060f, 0.075f, 1.0f);
        }

        glClearColor(clearColor.x, clearColor.y, clearColor.z, clearColor.w);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        if (state.demo == 0) {
            glUseProgram(sceneProgram);
            renderGallery(sceneProgram, sphere, cube, plane, state, state.time,
                          camera, aspect);
        } else if (state.demo == 1) {
            glUseProgram(terrainProgram);
            renderTerrain(terrainProgram, terrain, state, state.time, camera, aspect);
            if (state.showTrees) {
                glUseProgram(sceneProgram);
                renderTrees(sceneProgram, cube, sphere, state, state.time, camera, aspect);
            }
        } else if (state.demo == 2) {
            renderNoiseLab(screenProgram, screenVao, state, state.time, aspect);
        } else {
            glUseProgram(sceneProgram);
            renderBumpDemo(sceneProgram, sphere, plane, state, state.time,
                           camera, aspect);
        }
        return true;
    };

    // Optional single-demo capture, useful for the report and for smoke tests.
    if (cli.demo >= 0) {
        state.demo = cli.demo;
        camera.resetForDemo(state.demo);
        state.animate = false;

        // Render into an offscreen target so the capture size is independent
        // of whatever the window manager does to the window.
        GLuint captureFbo = 0, captureTexture = 0, captureDepth = 0;
        glGenFramebuffers(1, &captureFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, captureFbo);
        glGenTextures(1, &captureTexture);
        glBindTexture(GL_TEXTURE_2D, captureTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, cli.width, cli.height, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, captureTexture, 0);
        glGenRenderbuffers(1, &captureDepth);
        glBindRenderbuffer(GL_RENDERBUFFER, captureDepth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24,
                              cli.width, cli.height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                  GL_RENDERBUFFER, captureDepth);

        bool captureOk = glCheckFramebufferStatus(GL_FRAMEBUFFER) ==
                         GL_FRAMEBUFFER_COMPLETE;
        for (int i = 0; i < cli.renderFrames && captureOk; ++i) {
            glfwPollEvents();
            state.time += 1.0f / 60.0f;
            renderScene(cli.width, cli.height);
        }

        std::string path = cli.screenshotPath;
        if (path.empty()) {
            std::filesystem::create_directories("screenshots");
            path = "screenshots/demo" + std::to_string(state.demo + 1) + ".ppm";
        }
        if (captureOk && captureFramebuffer(path, cli.width, cli.height)) {
            std::cout << "Saved demo screenshot: " << path << std::endl;
        } else {
            std::cerr << "Could not save " << path << std::endl;
        }

        glDeleteRenderbuffers(1, &captureDepth);
        glDeleteTextures(1, &captureTexture);
        glDeleteFramebuffers(1, &captureFbo);
        glDeleteVertexArrays(1, &screenVao);
        sphere.destroy();
        cube.destroy();
        plane.destroy();
        terrain.destroy();
        cleanup(window);
        return 0;
    }

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGuiIO& io = ImGui::GetIO();
        float dt = std::min(io.DeltaTime, 0.05f);
        if (state.animate) state.time += dt;

        // Keyboard shortcuts (when ImGui is not typing).
        if (!io.WantCaptureKeyboard) {
            if (ImGui::IsKeyPressed(GLFW_KEY_1)) { state.demo = 0; camera.resetForDemo(0); }
            if (ImGui::IsKeyPressed(GLFW_KEY_2)) { state.demo = 1; camera.resetForDemo(1); }
            if (ImGui::IsKeyPressed(GLFW_KEY_3)) { state.demo = 2; camera.resetForDemo(2); }
            if (ImGui::IsKeyPressed(GLFW_KEY_4)) { state.demo = 3; camera.resetForDemo(3); }
            if (ImGui::IsKeyPressed(GLFW_KEY_B)) state.bumpEnabled = !state.bumpEnabled;
            if (ImGui::IsKeyPressed(GLFW_KEY_SPACE)) state.animate = !state.animate;
            if (ImGui::IsKeyPressed(GLFW_KEY_R)) camera.resetForDemo(state.demo);
            if (ImGui::IsKeyPressed(GLFW_KEY_N)) state.debugNormals = !state.debugNormals;
            if (ImGui::IsKeyPressed(GLFW_KEY_F)) state.screenshotRequested = true;
        }

        camera.update(io, state.demo != 2);

        // ---------------------------------------------------------------------
        // UI
        // ---------------------------------------------------------------------
        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(390, 640), ImGuiCond_FirstUseEver);
        ImGui::Begin("Procedural Noise and Textures");

        ImGui::Text("%.1f FPS  (%.2f ms/frame)", io.Framerate,
                    1000.0f / std::max(io.Framerate, 0.001f));
        ImGui::TextDisabled("Team 11, CG_04");

        ImGui::Separator();
        ImGui::Text("Demos");
        if (ImGui::Button("1  Materials", ImVec2(180, 0))) {
            state.demo = 0; camera.resetForDemo(0);
        }
        ImGui::SameLine();
        if (ImGui::Button("2  Landscape+Trees", ImVec2(180, 0))) {
            state.demo = 1; camera.resetForDemo(1);
        }
        if (ImGui::Button("3  Noise lab", ImVec2(180, 0))) {
            state.demo = 2; camera.resetForDemo(2);
        }
        ImGui::SameLine();
        if (ImGui::Button("4  Bump/animation", ImVec2(180, 0))) {
            state.demo = 3; camera.resetForDemo(3);
        }
        ImGui::TextDisabled("Keys 1..4 switch demo, B bump, Space pause, R reset, F screenshot");

        ImGui::Separator();
        ImGui::Text("Noise parameters");
        const char* noiseTypes[] = {"Value noise", "Perlin gradient", "Simplex"};
        ImGui::Combo("Base noise", &state.noiseType, noiseTypes, 3);
        const char* fadeModes[] = {"Quintic fade", "Cubic fade"};
        ImGui::Combo("Fade curve", &state.fadeMode, fadeModes, 2);
        ImGui::SliderInt("Octaves", &state.octaves, 1, 12);
        ImGui::SliderFloat("Persistence", &state.persistence, 0.1f, 0.9f);
        ImGui::SliderFloat("Lacunarity", &state.lacunarity, 1.5f, 3.0f);
        ImGui::SliderFloat("Base frequency", &state.frequency, 0.25f, 16.0f);
        ImGui::SliderFloat("Domain warp", &state.warpStrength, 0.0f, 1.5f);
        ImGui::Checkbox("Animate (time axis)", &state.animate);
        ImGui::SameLine();
        ImGui::Checkbox("Rotate objects", &state.rotateObjects);
        ImGui::SliderFloat("Ambient", &state.ambient, 0.0f, 0.6f);
        ImGui::SliderFloat("Shininess", &state.shininess, 2.0f, 128.0f);

        ImGui::Separator();
        if (state.demo == 0) {
            ImGui::Text("Demo 1: marble, wood and clouds on spheres");
            ImGui::TextDisabled("Stone cube uses bump; brick wall is the original texture.");
            ImGui::Checkbox("Bump mapping", &state.bumpEnabled);
            ImGui::SliderFloat("Bump strength", &state.bumpStrength, 0.0f, 0.8f);
        } else if (state.demo == 1) {
            ImGui::Text("Demo 2: Landscape + Trees (ShaderToy ref)");
            ImGui::SliderFloat("Terrain height", &state.terrainHeight, 0.5f, 12.0f);
            ImGui::SliderFloat("Water level", &state.waterLevel, 0.0f, 0.9f);
            ImGui::SliderInt("FBM layers", &state.terrainFbmLayers, 1, 6);

            ImGui::Separator();
            ImGui::Text("Terrain FBM weights (all layers)");
            ImGui::SliderFloat("FBM 1", &state.terrainOpt[0], 0.0f, 2.0f);
            ImGui::SliderFloat("FBM 2", &state.terrainOpt[1], 0.0f, 2.0f);
            ImGui::SliderFloat("FBM 3", &state.terrainOpt[2], 0.0f, 2.0f);
            ImGui::SliderFloat("FBM 4", &state.terrainOpt[3], 0.0f, 2.0f);
            ImGui::SliderFloat("FBM 5", &state.terrainOpt[4], 0.0f, 2.0f);
            ImGui::SliderFloat("FBM 6", &state.terrainOpt[5], 0.0f, 2.0f);

            ImGui::Separator();
            ImGui::Text("Trees (spawned from noise)");
            ImGui::Checkbox("Show trees", &state.showTrees);
            ImGui::SliderFloat("Tree density threshold", &state.treeDensity, 0.0f, 1.0f);
            ImGui::SliderFloat("Tree spacing", &state.treeSpacing, 1.0f, 30.0f);
            ImGui::SliderFloat("Tree scale", &state.treeScale, 0.2f, 3.0f);
            ImGui::SliderFloat("Tree noise scale", &state.treeNoiseScale, 0.01f, 1.5f);
            ImGui::SliderInt("Tree FBM layers", &state.treeFbmLayers, 1, 8);
            ImGui::SliderFloat("Tree FBM strength", &state.treeFbmStrength, 0.0f, 2.0f);
        } else if (state.demo == 2) {
            ImGui::Text("Demo 3: noise laboratory");
            const char* labModes[] = {
                "Raw base noise", "fBm", "Turbulence", "Domain-warped fBm",
                "fBm gradient magnitude", "fBm colour ramp"
            };
            ImGui::Combo("View", &state.labMode, labModes, 6);
            ImGui::SliderFloat("View scale", &state.viewScale, 0.25f, 8.0f);
        } else {
            ImGui::Text("Demo 4: noise-driven bump mapping");
            const char* materialNames[] = {
                "Marble", "Wood", "Clouds", "Stone", "Raw noise", "Plain",
                "Brick"
            };
            ImGui::Combo("Material", &state.material, materialNames, 7);
            ImGui::Checkbox("Bump mapping", &state.bumpEnabled);
            ImGui::SliderFloat("Bump strength", &state.bumpStrength, 0.0f, 0.8f);
            ImGui::Checkbox("Show perturbed normals", &state.debugNormals);
        }

        ImGui::Separator();
        ImGui::Text("Experiment harness");
        ImGui::InputText("Output directory", outputDirBuffer,
                         sizeof(outputDirBuffer));
        ImGui::SliderInt("Image size", &experimentSettings.resolution, 128, 1024);
        ImGui::SliderInt("Timed frames", &experimentSettings.frames, 1, 100);

        static bool typeSel[3] = {true, true, true};
        static bool fadeSel[2] = {true, true};
        static bool persistenceSel[3] = {true, true, true};
        static bool frequencySel[3] = {true, true, true};
        static const float persistenceValues[3] = {0.3f, 0.5f, 0.7f};
        static const float frequencyValues[3] = {2.0f, 4.0f, 8.0f};

        ImGui::TextDisabled("Base noise / fade / persistence / frequency");
        ImGui::Checkbox("Value", &typeSel[0]); ImGui::SameLine();
        ImGui::Checkbox("Perlin", &typeSel[1]); ImGui::SameLine();
        ImGui::Checkbox("Simplex", &typeSel[2]);
        ImGui::Checkbox("Quintic", &fadeSel[0]); ImGui::SameLine();
        ImGui::Checkbox("Cubic", &fadeSel[1]);
        ImGui::Checkbox("p=0.3", &persistenceSel[0]); ImGui::SameLine();
        ImGui::Checkbox("p=0.5", &persistenceSel[1]); ImGui::SameLine();
        ImGui::Checkbox("p=0.7", &persistenceSel[2]);
        ImGui::Checkbox("f=2", &frequencySel[0]); ImGui::SameLine();
        ImGui::Checkbox("f=4", &frequencySel[1]); ImGui::SameLine();
        ImGui::Checkbox("f=8", &frequencySel[2]);

        if (!experiment.running()) {
            if (ImGui::Button("Run full parameter sweep")) {
                experimentSettings.outputDir = outputDirBuffer;
                experimentSettings.maxOctaves = 12;
                experimentSettings.types.clear();
                experimentSettings.fades.clear();
                experimentSettings.persistences.clear();
                experimentSettings.frequencies.clear();
                for (int i = 0; i < 3; ++i)
                    if (typeSel[i]) experimentSettings.types.push_back(i);
                for (int i = 0; i < 2; ++i)
                    if (fadeSel[i]) experimentSettings.fades.push_back(i);
                for (int i = 0; i < 3; ++i)
                    if (persistenceSel[i])
                        experimentSettings.persistences.push_back(persistenceValues[i]);
                for (int i = 0; i < 3; ++i)
                    if (frequencySel[i])
                        experimentSettings.frequencies.push_back(frequencyValues[i]);

                if (!experiment.start(screenProgram, experimentSettings)) {
                    std::cerr << experiment.status() << std::endl;
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Export screenshot")) state.screenshotRequested = true;
        } else {
            ImGui::ProgressBar(experiment.progress(), ImVec2(-1, 0));
            if (ImGui::Button("Cancel experiment")) experiment.cancel();
        }
        ImGui::TextWrapped("%s", experiment.status().c_str());

        ImGui::Separator();
        ImGui::TextDisabled("Headless sweep:");
        ImGui::TextDisabled("./Project --experiment experiments/run");
        ImGui::TextDisabled("Analyze:");
        ImGui::TextDisabled("./noise_analysis --batch experiments/run");

        ImGui::End();

        // One experiment configuration per frame keeps the UI responsive.
        if (experiment.running()) experiment.step();

        int displayWidth = 0, displayHeight = 0;
        glfwGetFramebufferSize(window, &displayWidth, &displayHeight);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (!renderScene(displayWidth, displayHeight)) {
            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            glfwSwapBuffers(window);
            continue;
        }

        if (state.screenshotRequested) {
            saveScreenshot(displayWidth, displayHeight);
            state.screenshotRequested = false;
        }

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    experiment.shutdown();
    sphere.destroy();
    cube.destroy();
    plane.destroy();
    terrain.destroy();
    glDeleteVertexArrays(1, &screenVao);
    cleanup(window);
    return 0;
}
