// -----------------------------------------------------------------------------
// noise_analysis -- small C++ spectral analysis tool for the CG_04 project.
//
// Reads the PPM images exported by the experiment harness and computes
//   * a 2D FFT power spectrum,
//   * the radially averaged power spectrum,
//   * the angularly averaged power spectrum,
//   * a log-log spectral slope and anisotropy estimate,
//   * optional RMSE against a reference image.
//
// Examples:
//   ./noise_analysis image.ppm --radial radial.csv --angular angular.csv
//   ./noise_analysis --batch experiments/run
// -----------------------------------------------------------------------------

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

namespace {

using Complex = std::complex<double>;
constexpr double kPi = 3.14159265358979323846;

struct Image {
    int width = 0;
    int height = 0;
    std::vector<unsigned char> rgb;
};

std::string nextToken(std::istream& input) {
    std::string token;
    while (input >> token) {
        if (!token.empty() && token[0] == '#') {
            std::string ignored;
            std::getline(input, ignored);
            continue;
        }
        return token;
    }
    return {};
}

bool readPPM(const std::string& path, Image& image) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;

    std::string magic = nextToken(input);
    if (magic != "P6") {
        std::cerr << path << ": only binary P6 PPM is supported" << std::endl;
        return false;
    }

    image.width = std::stoi(nextToken(input));
    image.height = std::stoi(nextToken(input));
    int maxValue = std::stoi(nextToken(input));
    if (image.width <= 0 || image.height <= 0 || maxValue != 255) {
        std::cerr << path << ": unsupported PPM header" << std::endl;
        return false;
    }

    input.get(); // single whitespace after the header
    image.rgb.resize(static_cast<size_t>(image.width) * image.height * 3);
    input.read(reinterpret_cast<char*>(image.rgb.data()),
               static_cast<std::streamsize>(image.rgb.size()));
    return static_cast<bool>(input);
}

int nextPowerOfTwo(int value) {
    int p = 1;
    while (p < value) p <<= 1;
    return p;
}

void fft1d(std::vector<Complex>& a) {
    int n = static_cast<int>(a.size());
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }

    for (int len = 2; len <= n; len <<= 1) {
        double angle = -2.0 * kPi / len;
        Complex wlen(std::cos(angle), std::sin(angle));
        for (int i = 0; i < n; i += len) {
            Complex w(1.0, 0.0);
            for (int j = 0; j < len / 2; ++j) {
                Complex u = a[i + j];
                Complex v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

void fft2d(std::vector<Complex>& data, int width, int height) {
    int maxDim = std::max(width, height);
    std::vector<Complex> line(maxDim);

    for (int y = 0; y < height; ++y) {
        line.resize(maxDim);
        for (int x = 0; x < width; ++x) line[x] = data[y * width + x];
        line.resize(width);
        fft1d(line);
        for (int x = 0; x < width; ++x) data[y * width + x] = line[x];
    }

    for (int x = 0; x < width; ++x) {
        line.resize(maxDim);
        for (int y = 0; y < height; ++y) line[y] = data[y * width + x];
        line.resize(height);
        fft1d(line);
        for (int y = 0; y < height; ++y) data[y * width + x] = line[y];
    }
}

void computeSpectrum(const Image& image, std::vector<double>& radial,
                     std::vector<double>& angular, double& slope,
                     double& anisotropy, double& meanPower) {
    int paddedWidth = nextPowerOfTwo(image.width);
    int paddedHeight = nextPowerOfTwo(image.height);

    double mean = 0.0;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            size_t i = (static_cast<size_t>(y) * image.width + x) * 3;
            double l = (0.2126 * image.rgb[i] + 0.7152 * image.rgb[i + 1] +
                        0.0722 * image.rgb[i + 2]) / 255.0;
            mean += l;
        }
    }
    mean /= static_cast<double>(image.width) * image.height;

    std::vector<Complex> data(static_cast<size_t>(paddedWidth) * paddedHeight,
                              Complex(0.0, 0.0));
    for (int y = 0; y < image.height; ++y) {
        double wy = 0.5 - 0.5 * std::cos(2.0 * kPi * y /
                                        std::max(1, image.height - 1));
        for (int x = 0; x < image.width; ++x) {
            double wx = 0.5 - 0.5 * std::cos(2.0 * kPi * x /
                                            std::max(1, image.width - 1));
            size_t i = (static_cast<size_t>(y) * image.width + x) * 3;
            double l = (0.2126 * image.rgb[i] + 0.7152 * image.rgb[i + 1] +
                        0.0722 * image.rgb[i + 2]) / 255.0;
            data[static_cast<size_t>(y) * paddedWidth + x] =
                Complex((l - mean) * wx * wy, 0.0);
        }
    }

    fft2d(data, paddedWidth, paddedHeight);

    const int radialBins = 128;
    const int angularBins = 72;
    const double maxRadius = 0.5;
    std::vector<double> radialSum(radialBins, 0.0);
    std::vector<double> radialCount(radialBins, 0.0);
    std::vector<double> angularSum(angularBins, 0.0);
    std::vector<double> angularCount(angularBins, 0.0);

    double totalPower = 0.0;
    double totalCount = 0.0;

    for (int y = 0; y < paddedHeight; ++y) {
        double fy = (y <= paddedHeight / 2) ? y : y - paddedHeight;
        fy /= paddedHeight;

        for (int x = 0; x < paddedWidth; ++x) {
            double fx = (x <= paddedWidth / 2) ? x : x - paddedWidth;
            fx /= paddedWidth;

            Complex value = data[static_cast<size_t>(y) * paddedWidth + x];
            double power = std::norm(value) /
                           (static_cast<double>(paddedWidth) * paddedHeight);
            totalPower += power;
            totalCount += 1.0;

            double r = std::sqrt(fx * fx + fy * fy);
            if (r < maxRadius) {
                int bin = static_cast<int>(r / maxRadius * radialBins);
                bin = std::min(bin, radialBins - 1);
                radialSum[bin] += power;
                radialCount[bin] += 1.0;
            }

            if (r > 0.02 && r < 0.45) {
                double angle = std::atan2(fy, fx);
                if (angle < 0.0) angle += 2.0 * kPi;
                int bin = static_cast<int>(angle / (2.0 * kPi) * angularBins);
                bin = std::min(bin, angularBins - 1);
                angularSum[bin] += power;
                angularCount[bin] += 1.0;
            }
        }
    }

    radial.resize(radialBins);
    for (int i = 0; i < radialBins; ++i) {
        radial[i] = radialCount[i] > 0.0 ? radialSum[i] / radialCount[i] : 0.0;
    }

    angular.resize(angularBins);
    for (int i = 0; i < angularBins; ++i) {
        angular[i] = angularCount[i] > 0.0 ? angularSum[i] / angularCount[i] : 0.0;
    }

    meanPower = totalCount > 0.0 ? totalPower / totalCount : 0.0;

    // Log-log fit on the radial spectrum, ignoring DC and the noisy tail.
    double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
    int count = 0;
    for (int i = 1; i < radialBins; ++i) {
        double freq = (i + 0.5) / radialBins * maxRadius;
        if (freq < 0.01 || freq > 0.45 || radial[i] <= 0.0) continue;
        double x = std::log10(freq);
        double y = std::log10(radial[i]);
        sx += x; sy += y; sxx += x * x; sxy += x * y;
        ++count;
    }
    if (count > 2) {
        double denom = count * sxx - sx * sx;
        slope = denom != 0.0 ? (count * sxy - sx * sy) / denom : 0.0;
    } else {
        slope = 0.0;
    }

    double minAngular = angular.empty() ? 0.0 : angular[0];
    double maxAngular = minAngular;
    double sumAngular = 0.0;
    for (double value : angular) {
        minAngular = std::min(minAngular, value);
        maxAngular = std::max(maxAngular, value);
        sumAngular += value;
    }
    double meanAngular = angular.empty() ? 0.0 : sumAngular / angular.size();
    anisotropy = (meanAngular > 0.0)
                     ? (maxAngular - minAngular) / (maxAngular + minAngular + 1e-12)
                     : 0.0;
}

void writeRadialCSV(const std::string& path, const std::vector<double>& radial) {
    std::ofstream out(path);
    if (!out) return;
    out << "frequency,power\n";
    double maxRadius = 0.5;
    for (size_t i = 0; i < radial.size(); ++i) {
        double frequency = (i + 0.5) / radial.size() * maxRadius;
        out << std::setprecision(10) << frequency << "," << radial[i] << "\n";
    }
}

void writeAngularCSV(const std::string& path, const std::vector<double>& angular) {
    std::ofstream out(path);
    if (!out) return;
    out << "angle_radians,power\n";
    for (size_t i = 0; i < angular.size(); ++i) {
        double angle = (i + 0.5) / angular.size() * 2.0 * kPi;
        out << std::setprecision(10) << angle << "," << angular[i] << "\n";
    }
}

double rmse(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) {
        std::cerr << "RMSE images have different dimensions" << std::endl;
        return -1.0;
    }
    double sum = 0.0;
    for (size_t i = 0; i < a.rgb.size(); ++i) {
        double d = (a.rgb[i] - b.rgb[i]) / 255.0;
        sum += d * d;
    }
    return std::sqrt(sum / static_cast<double>(a.rgb.size()));
}

void printUsage() {
    std::cout
        << "Usage:\n"
        << "  noise_analysis <image.ppm> [--radial out.csv] [--angular out.csv]\n"
        << "                            [--rmse reference.ppm]\n"
        << "  noise_analysis --batch <experiment_dir> [--out spectra.csv]\n"
        << "                            [--radial-dir dir] [--limit N]\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        printUsage();
        return 1;
    }

    std::string input;
    std::string batchDir;
    std::string outputCSV;
    std::string radialPath;
    std::string angularPath;
    std::string radialDir;
    std::string rmsePath;
    int limit = 0;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << arg << std::endl;
                std::exit(1);
            }
            return argv[++i];
        };

        if (arg == "--batch") {
            batchDir = next();
        } else if (arg == "--out") {
            outputCSV = next();
        } else if (arg == "--radial") {
            radialPath = next();
        } else if (arg == "--angular") {
            angularPath = next();
        } else if (arg == "--radial-dir") {
            radialDir = next();
        } else if (arg == "--rmse") {
            rmsePath = next();
        } else if (arg == "--limit") {
            limit = std::max(0, std::stoi(next()));
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "Unknown option: " << arg << std::endl;
            return 1;
        } else {
            input = arg;
        }
    }

    if (!batchDir.empty()) {
        std::filesystem::path dir(batchDir);
        std::filesystem::path imageDir = dir / "images";
        if (!std::filesystem::exists(imageDir)) imageDir = dir;

        std::vector<std::filesystem::path> images;
        for (const auto& entry : std::filesystem::directory_iterator(imageDir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".ppm") {
                images.push_back(entry.path());
            }
        }
        std::sort(images.begin(), images.end());
        if (limit > 0 && static_cast<int>(images.size()) > limit) {
            images.resize(limit);
        }

        std::filesystem::create_directories(dir / "analysis");
        if (outputCSV.empty()) outputCSV = (dir / "analysis" / "spectra.csv").string();
        if (!radialDir.empty()) {
            std::filesystem::create_directories(radialDir);
        }

        std::ofstream out(outputCSV);
        if (!out) {
            std::cerr << "Could not write " << outputCSV << std::endl;
            return 1;
        }
        out << "image,width,height,slope,anisotropy,mean_power\n";

        int done = 0;
        for (const auto& path : images) {
            Image image;
            if (!readPPM(path.string(), image)) continue;

            std::vector<double> radial, angular;
            double slope = 0.0, anisotropy = 0.0, meanPower = 0.0;
            computeSpectrum(image, radial, angular, slope, anisotropy, meanPower);

            out << path.filename().string() << ","
                << image.width << "," << image.height << ","
                << std::setprecision(8) << slope << ","
                << anisotropy << "," << meanPower << "\n";

            if (!radialDir.empty()) {
                writeRadialCSV((std::filesystem::path(radialDir) /
                                (path.stem().string() + "_radial.csv")).string(),
                               radial);
            }

            ++done;
            if (done % 25 == 0 || done == static_cast<int>(images.size())) {
                std::cout << "Analyzed " << done << "/" << images.size()
                          << " images" << std::endl;
            }
        }

        std::cout << "Wrote " << outputCSV << std::endl;
        return 0;
    }

    if (input.empty()) {
        printUsage();
        return 1;
    }

    Image image;
    if (!readPPM(input, image)) {
        std::cerr << "Could not read " << input << std::endl;
        return 1;
    }

    std::vector<double> radial, angular;
    double slope = 0.0, anisotropy = 0.0, meanPower = 0.0;
    computeSpectrum(image, radial, angular, slope, anisotropy, meanPower);

    if (!radialPath.empty()) {
        writeRadialCSV(radialPath, radial);
        std::cout << "Wrote " << radialPath << std::endl;
    }
    if (!angularPath.empty()) {
        writeAngularCSV(angularPath, angular);
        std::cout << "Wrote " << angularPath << std::endl;
    }

    std::cout << "image: " << input << "\n"
              << "size: " << image.width << "x" << image.height << "\n"
              << "spectral slope: " << std::setprecision(6) << slope << "\n"
              << "anisotropy: " << anisotropy << "\n"
              << "mean power: " << meanPower << std::endl;

    if (!rmsePath.empty()) {
        Image reference;
        if (!readPPM(rmsePath, reference)) {
            std::cerr << "Could not read " << rmsePath << std::endl;
            return 1;
        }
        double value = rmse(image, reference);
        if (value >= 0.0) {
            std::cout << "RMSE: " << std::setprecision(8) << value << std::endl;
        }
    }

    return 0;
}
