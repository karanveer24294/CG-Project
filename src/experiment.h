#pragma once

#include "utils.h"

#include <fstream>
#include <string>
#include <vector>

struct ExperimentSettings {
    std::string outputDir = "experiments/run";
    int resolution = 512;
    int frames = 20;
    int warmup = 3;
    int maxOctaves = 12;

    std::vector<int> types{0, 1, 2};                 // value, Perlin, simplex
    std::vector<float> persistences{0.3f, 0.5f, 0.7f};
    std::vector<float> frequencies{2.0f, 4.0f, 8.0f};
    std::vector<int> fades{0, 1};                    // quintic, cubic
};

// Writes a binary PPM.  The input is tightly packed RGBA and is flipped
// vertically when flipY is true (OpenGL's origin is bottom-left).
bool savePPM(const std::string& path, int width, int height,
             const unsigned char* rgba, bool flipY);

class ExperimentRunner {
public:
    ~ExperimentRunner();

    bool start(GLuint screenProgram, const ExperimentSettings& settings);
    void step();
    void cancel();
    void shutdown();

    bool running() const { return running_; }
    bool finished() const { return finished_; }
    float progress() const;
    int completed() const { return completed_; }
    int total() const { return static_cast<int>(jobs_.size()); }
    const std::string& status() const { return status_; }
    const std::string& outputDir() const { return settings_.outputDir; }
    const std::string& csvPath() const { return csvPath_; }

private:
    struct Job {
        int type = 1;
        float persistence = 0.5f;
        float frequency = 4.0f;
        int fade = 0;
        int octaves = 1;
        bool reference = false;
    };

    void renderJob(const Job& job);
    void finish();
    void releaseResources();
    std::string imageName(const Job& job) const;

    GLuint program_ = 0;
    GLuint fbo_ = 0;
    GLuint colorTexture_ = 0;
    GLuint screenVao_ = 0;
    GLuint query_ = 0;

    ExperimentSettings settings_;
    std::vector<Job> jobs_;
    size_t jobIndex_ = 0;
    int completed_ = 0;
    bool running_ = false;
    bool finished_ = false;
    bool referenceValid_ = false;

    std::vector<unsigned char> referencePixels_;
    std::vector<unsigned char> pixels_;
    std::string csvPath_;
    std::string status_;
    std::ofstream* csv_ = nullptr;
};
