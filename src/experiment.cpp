#include "experiment.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {

const char* typeName(int type) {
    if (type == 0) return "value";
    if (type == 1) return "perlin";
    return "simplex";
}

const char* fadeName(int fade) {
    return fade == 0 ? "quintic" : "cubic";
}

float referenceAmplitudeSum(float persistence, int maxOctaves) {
    float sum = 0.0f;
    float amplitude = 1.0f;
    for (int i = 0; i < maxOctaves; ++i) {
        sum += amplitude;
        amplitude *= persistence;
    }
    return std::max(sum, 1e-6f);
}

std::string fmt(float value, int precision) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(precision) << value;
    return ss.str();
}

void setInt(GLuint program, const char* name, int value) {
    glUniform1i(glGetUniformLocation(program, name), value);
}

void setFloat(GLuint program, const char* name, float value) {
    glUniform1f(glGetUniformLocation(program, name), value);
}

} // namespace

bool savePPM(const std::string& path, int width, int height,
             const unsigned char* rgba, bool flipY) {
    std::filesystem::path p(path);
    if (p.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
    }

    std::ofstream out(path, std::ios::binary);
    if (!out) return false;

    out << "P6\n" << width << " " << height << "\n255\n";
    std::vector<unsigned char> row(static_cast<size_t>(width) * 3);
    for (int y = 0; y < height; ++y) {
        int sy = flipY ? (height - 1 - y) : y;
        const unsigned char* src = rgba + static_cast<size_t>(sy) * width * 4;
        for (int x = 0; x < width; ++x) {
            row[static_cast<size_t>(x) * 3 + 0] = src[x * 4 + 0];
            row[static_cast<size_t>(x) * 3 + 1] = src[x * 4 + 1];
            row[static_cast<size_t>(x) * 3 + 2] = src[x * 4 + 2];
        }
        out.write(reinterpret_cast<const char*>(row.data()),
                  static_cast<std::streamsize>(row.size()));
    }
    return static_cast<bool>(out);
}

ExperimentRunner::~ExperimentRunner() {
    shutdown();
}

bool ExperimentRunner::start(GLuint screenProgram, const ExperimentSettings& settings) {
    shutdown();

    if (screenProgram == 0) {
        status_ = "Experiment needs the screen shader.";
        return false;
    }

    settings_ = settings;
    settings_.resolution = std::max(16, settings_.resolution);
    settings_.frames = std::max(1, settings_.frames);
    settings_.warmup = std::max(0, settings_.warmup);
    settings_.maxOctaves = std::clamp(settings_.maxOctaves, 1, 12);
    if (settings_.types.empty()) settings_.types = {1};
    if (settings_.persistences.empty()) settings_.persistences = {0.5f};
    if (settings_.frequencies.empty()) settings_.frequencies = {4.0f};
    if (settings_.fades.empty()) settings_.fades = {0};

    std::error_code ec;
    std::filesystem::create_directories(settings_.outputDir + "/images", ec);
    if (ec) {
        status_ = "Could not create experiment directory.";
        return false;
    }

    jobs_.clear();
    for (int type : settings_.types) {
        for (float persistence : settings_.persistences) {
            for (float frequency : settings_.frequencies) {
                for (int fade : settings_.fades) {
                    // Render the 12-octave reference first, then N = 1..11.
                    Job reference;
                    reference.type = type;
                    reference.persistence = persistence;
                    reference.frequency = frequency;
                    reference.fade = fade;
                    reference.octaves = settings_.maxOctaves;
                    reference.reference = true;
                    jobs_.push_back(reference);

                    for (int n = 1; n < settings_.maxOctaves; ++n) {
                        Job job = reference;
                        job.octaves = n;
                        job.reference = false;
                        jobs_.push_back(job);
                    }
                }
            }
        }
    }

    csvPath_ = settings_.outputDir + "/measurements.csv";
    csv_ = new std::ofstream(csvPath_, std::ios::out | std::ios::trunc);
    if (!csv_ || !*csv_) {
        status_ = "Could not open measurements.csv.";
        delete csv_;
        csv_ = nullptr;
        return false;
    }
    *csv_ << "image,type,persistence,frequency,fade,octaves,resolution,frames,"
             "gpu_ms,rmse_vs_ref,mean,stddev\n";

    {
        std::ofstream settingsFile(settings_.outputDir + "/settings.txt");
        if (settingsFile) {
            settingsFile << "resolution " << settings_.resolution << "\n";
            settingsFile << "frames " << settings_.frames << "\n";
            settingsFile << "warmup " << settings_.warmup << "\n";
            settingsFile << "max_octaves " << settings_.maxOctaves << "\n";
            settingsFile << "types";
            for (int v : settings_.types) settingsFile << " " << v;
            settingsFile << "\nfades";
            for (int v : settings_.fades) settingsFile << " " << v;
            settingsFile << "\npersistences";
            for (float v : settings_.persistences) settingsFile << " " << v;
            settingsFile << "\nfrequencies";
            for (float v : settings_.frequencies) settingsFile << " " << v;
            settingsFile << "\n";
        }
    }

    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);

    glGenTextures(1, &colorTexture_);
    glBindTexture(GL_TEXTURE_2D, colorTexture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, settings_.resolution,
                 settings_.resolution, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, colorTexture_, 0);

    GLenum fboStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (fboStatus != GL_FRAMEBUFFER_COMPLETE) {
        status_ = "Experiment framebuffer is incomplete.";
        releaseResources();
        return false;
    }

    glGenVertexArrays(1, &screenVao_);
    glGenQueries(1, &query_);

    program_ = screenProgram;
    jobIndex_ = 0;
    completed_ = 0;
    referenceValid_ = false;
    referencePixels_.assign(static_cast<size_t>(settings_.resolution) *
                                settings_.resolution * 4, 0);
    pixels_.assign(referencePixels_.size(), 0);

    running_ = true;
    finished_ = false;
    status_ = "Starting experiment...";
    return true;
}

void ExperimentRunner::releaseResources() {
    if (query_) { glDeleteQueries(1, &query_); query_ = 0; }
    if (screenVao_) { glDeleteVertexArrays(1, &screenVao_); screenVao_ = 0; }
    if (fbo_) { glDeleteFramebuffers(1, &fbo_); fbo_ = 0; }
    if (colorTexture_) { glDeleteTextures(1, &colorTexture_); colorTexture_ = 0; }
    if (csv_) {
        csv_->close();
        delete csv_;
        csv_ = nullptr;
    }
}

void ExperimentRunner::finish() {
    releaseResources();
    running_ = false;
    finished_ = true;
    status_ = "Finished " + std::to_string(completed_) + " images. CSV: " + csvPath_;
    std::cout << status_ << std::endl;
}

void ExperimentRunner::shutdown() {
    releaseResources();
    running_ = false;
    jobs_.clear();
    jobIndex_ = 0;
    completed_ = 0;
}

void ExperimentRunner::cancel() {
    releaseResources();
    running_ = false;
    status_ = "Experiment cancelled.";
}

float ExperimentRunner::progress() const {
    if (jobs_.empty()) return 0.0f;
    return static_cast<float>(jobIndex_) / static_cast<float>(jobs_.size());
}

std::string ExperimentRunner::imageName(const Job& job) const {
    std::ostringstream ss;
    ss << typeName(job.type)
       << "_" << fadeName(job.fade)
       << "_p" << fmt(job.persistence, 2)
       << "_f" << fmt(job.frequency, 1)
       << "_N" << std::setw(2) << std::setfill('0') << job.octaves;
    return ss.str();
}

void ExperimentRunner::step() {
    if (!running_ || finished_ || jobIndex_ >= jobs_.size()) return;

    const Job& job = jobs_[jobIndex_];
    renderJob(job);

    if (job.reference) {
        referenceValid_ = true;
    }

    ++jobIndex_;
    ++completed_;

    if (jobIndex_ >= jobs_.size()) {
        finish();
    } else {
        std::ostringstream ss;
        ss << "Rendered " << completed_ << "/" << jobs_.size()
           << "  [" << imageName(job) << "]";
        status_ = ss.str();
    }
}

void ExperimentRunner::renderJob(const Job& job) {
    GLint previousFbo = 0;
    GLint previousViewport[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
    glGetIntegerv(GL_VIEWPORT, previousViewport);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, settings_.resolution, settings_.resolution);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glUseProgram(program_);

    setInt(program_, "uNoiseType", job.type);
    setInt(program_, "uFadeMode", job.fade);
    setInt(program_, "uOctaves", job.octaves);
    setFloat(program_, "uPersistence", job.persistence);
    setFloat(program_, "uLacunarity", 2.0f);
    setFloat(program_, "uFrequency", job.frequency);
    setFloat(program_, "uWarpStrength", 0.0f);
    setFloat(program_, "uTime", 0.0f);
    setInt(program_, "uAnimate", 0);
    setInt(program_, "uViewMode", 1);
    setFloat(program_, "uViewScale", 2.0f);
    setFloat(program_, "uAspect", 1.0f);
    setInt(program_, "uRawOutput", 1);
    setFloat(program_, "uReferenceScale",
             1.8f / referenceAmplitudeSum(job.persistence, settings_.maxOctaves));

    glBindVertexArray(screenVao_);
    for (int i = 0; i < settings_.warmup; ++i) {
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    glBeginQuery(GL_TIME_ELAPSED, query_);
    for (int i = 0; i < settings_.frames; ++i) {
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glEndQuery(GL_TIME_ELAPSED);

    GLuint64 elapsedNs = 0;
    glGetQueryObjectui64v(query_, GL_QUERY_RESULT, &elapsedNs);
    glReadPixels(0, 0, settings_.resolution, settings_.resolution,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels_.data());
    glBindVertexArray(0);

    const std::string name = imageName(job);
    savePPM(settings_.outputDir + "/images/" + name + ".ppm",
            settings_.resolution, settings_.resolution, pixels_.data(), true);

    double rmse = 0.0;
    double mean = 0.0;
    double variance = 0.0;

    size_t pixelCount = static_cast<size_t>(settings_.resolution) *
                        settings_.resolution;
    for (size_t i = 0; i < pixelCount; ++i) {
        double r = pixels_[i * 4 + 0] / 255.0;
        double g = pixels_[i * 4 + 1] / 255.0;
        double b = pixels_[i * 4 + 2] / 255.0;
        mean += (r + g + b) / 3.0;
    }
    mean /= static_cast<double>(pixelCount);

    for (size_t i = 0; i < pixelCount; ++i) {
        double r = pixels_[i * 4 + 0] / 255.0;
        double g = pixels_[i * 4 + 1] / 255.0;
        double b = pixels_[i * 4 + 2] / 255.0;
        double l = (r + g + b) / 3.0;
        double d = l - mean;
        variance += d * d;

        if (referenceValid_ && referencePixels_.size() == pixels_.size()) {
            double rr = (r - referencePixels_[i * 4 + 0] / 255.0);
            double rg = (g - referencePixels_[i * 4 + 1] / 255.0);
            double rb = (b - referencePixels_[i * 4 + 2] / 255.0);
            rmse += rr * rr + rg * rg + rb * rb;
        }
    }
    variance /= static_cast<double>(pixelCount);
    if (referenceValid_ && referencePixels_.size() == pixels_.size()) {
        rmse = std::sqrt(rmse / (3.0 * static_cast<double>(pixelCount)));
    }

    if (job.reference) {
        referencePixels_ = pixels_;
        rmse = 0.0;
    }

    if (csv_ && *csv_) {
        *csv_ << name << ","
              << typeName(job.type) << ","
              << fmt(job.persistence, 3) << ","
              << fmt(job.frequency, 3) << ","
              << fadeName(job.fade) << ","
              << job.octaves << ","
              << settings_.resolution << ","
              << settings_.frames << ","
              << fmt(static_cast<float>(elapsedNs) /
                         (1000.0f * 1000.0f * settings_.frames), 4) << ","
              << fmt(static_cast<float>(rmse), 6) << ","
              << fmt(static_cast<float>(mean), 6) << ","
              << fmt(static_cast<float>(std::sqrt(variance)), 6) << "\n";
        csv_->flush();
    }

    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFbo));
    glViewport(previousViewport[0], previousViewport[1],
               previousViewport[2], previousViewport[3]);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
}
