#include "utils.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace {

std::string readTextFile(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return {};
    std::ostringstream ss;
    ss << input.rdbuf();
    return ss.str();
}

std::string preprocessIncludes(const std::string& filename, int depth) {
    if (depth > 8) {
        std::cerr << "Shader include depth exceeded at " << filename << std::endl;
        return {};
    }

    std::string source = readTextFile(filename);
    if (source.empty()) return {};

    std::string directory = ".";
    size_t slash = filename.find_last_of("/\\");
    if (slash != std::string::npos) directory = filename.substr(0, slash);

    std::istringstream input(source);
    std::ostringstream output;
    std::string line;

    while (std::getline(input, line)) {
        size_t start = line.find_first_not_of(" \t");
        if (start != std::string::npos && line.compare(start, 9, "#include ") == 0) {
            size_t q1 = line.find('"', start);
            size_t q2 = (q1 == std::string::npos) ? std::string::npos
                                                  : line.find('"', q1 + 1);
            if (q1 != std::string::npos && q2 != std::string::npos) {
                std::string includeName = line.substr(q1 + 1, q2 - q1 - 1);
                std::string includePath = directory + "/" + includeName;
                std::string included = preprocessIncludes(includePath, depth + 1);
                if (included.empty()) {
                    includePath = "./shaders/" + includeName;
                    included = preprocessIncludes(includePath, depth + 1);
                }
                if (!included.empty()) {
                    output << included << "\n";
                    continue;
                }
                std::cerr << "Could not resolve shader include " << includeName
                          << " from " << filename << std::endl;
            }
        }
        output << line << "\n";
    }

    return output.str();
}

} // namespace

void cleanup(GLFWwindow* window) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();
}

void setVAO(unsigned int &VAO) {
    glBindVertexArray(VAO);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
}

// Print error log
void printLog(GLuint object) {
    GLint log_length = 0;
    if (glIsShader(object))
        glGetShaderiv(object, GL_INFO_LOG_LENGTH, &log_length);
    else if (glIsProgram(object))
        glGetProgramiv(object, GL_INFO_LOG_LENGTH, &log_length);
    else {
        fprintf(stderr, "printlog: Not a shader or a program\n");
        return;
    }

    char* log = (char*)malloc(log_length + 1);

    if (glIsShader(object))
        glGetShaderInfoLog(object, log_length, NULL, log);
    else
        glGetProgramInfoLog(object, log_length, NULL, log);

    if (log) {
        log[log_length] = '\0';
        fprintf(stderr, "%s", log);
        free(log);
    }
}

GLuint createShader(const char* filename, GLenum type) {
    std::string source = preprocessIncludes(filename, 0);
    if (source.empty()) {
        fprintf(stderr, "Error opening %s\n", filename);
        return 0;
    }

    const GLchar* sourcePtr = source.c_str();
    GLuint res = glCreateShader(type);
    glShaderSource(res, 1, &sourcePtr, NULL);
    glCompileShader(res);

    GLint compile_ok = GL_FALSE;
    glGetShaderiv(res, GL_COMPILE_STATUS, &compile_ok);
    if (compile_ok == GL_FALSE) {
        fprintf(stderr, "%s:\n", filename);
        printLog(res);
        glDeleteShader(res);
        return 0;
    }

    return res;
}

const char * setGLSLVersion() {
#if __APPLE__
    // GL 3.3 + GLSL 330 core
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    const char* glsl_version = "#version 330";
#else
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    const char* glsl_version = "#version 330";
#endif

    return glsl_version;
}

int openGLInit() {
#if defined(IMGUI_IMPL_OPENGL_LOADER_GL3W)
    bool err = gl3wInit() != 0;
#elif defined(IMGUI_IMPL_OPENGL_LOADER_GLEW)
    bool err = glewInit() != GLEW_OK;
#elif defined(IMGUI_IMPL_OPENGL_LOADER_GLAD)
    bool err = gladLoadGL() == 0;
#elif defined(IMGUI_IMPL_OPENGL_LOADER_GLAD2)
    bool err = gladLoadGL(glfwGetProcAddress) == 0;
#elif defined(IMGUI_IMPL_OPENGL_LOADER_GLBINDING2)
    bool err = false;
    glbinding::Binding::initialize();
#elif defined(IMGUI_IMPL_OPENGL_LOADER_GLBINDING3)
    bool err = false;
    glbinding::initialize([](const char* name) { return (glbinding::ProcAddress)glfwGetProcAddress(name); });
#else
    bool err = false;
#endif
    if (err) {
        fprintf(stderr, "Failed to initialize OpenGL loader!\n");
        exit(1);
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glPointSize(10.0f);
    glEnable(GL_LINE_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);

    return 0;
}

unsigned int createProgram(const char *vshader_filename, const char* fshader_filename) {
    GLuint vs, fs;
    if ((vs = createShader(vshader_filename, GL_VERTEX_SHADER)) == 0) return 0;
    if ((fs = createShader(fshader_filename, GL_FRAGMENT_SHADER)) == 0) return 0;

    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    GLint link_ok;
    glGetProgramiv(program, GL_LINK_STATUS, &link_ok);
    if (!link_ok) {
        std::cerr << "Linking error:" << std::endl;
        printLog(program);
        glDeleteShader(vs);
        glDeleteShader(fs);
        glDeleteProgram(program);
        return 0;
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    return program;
}

char * getShaderCode(const char* filename) {
    std::string source = preprocessIncludes(filename, 0);
    if (source.empty()) return nullptr;
    char* content = static_cast<char*>(malloc(source.size() + 1));
    if (!content) return nullptr;
    std::memcpy(content, source.c_str(), source.size() + 1);
    return content;
}

static void glfw_error_callback(int error, const char* description) {
    fprintf(stderr, "Glfw Error %d: %s\n", error, description);
}

GLFWwindow* setupWindow(int width, int height, bool visible) {
    glfwSetErrorCallback(glfw_error_callback);
    // GLEW is a GLX-only loader; force X11 so a GLX display exists.
    // (Under Wayland, GLFW picks EGL and glewInit() returns NO_GLX_DISPLAY.)
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
    if (!glfwInit()) {
        fprintf(stderr, "Failed to initialize GLFW\n");
        exit(1);
    }

    const char *glsl_version = setGLSLVersion();

    glfwWindowHint(GLFW_SAMPLES, 4);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    glfwWindowHint(GLFW_VISIBLE, visible ? GLFW_TRUE : GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(width, height,
                                          "Procedural Noise and Textures - Team 11",
                                          NULL, NULL);
    if (window == NULL) {
        fprintf(stderr, "Failed to create GLFW window\n");
        glfwTerminate();
        exit(1);
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    int status = openGLInit();
    if (!status) {
        std::cout << "Initialized OpenGL successfully" << std::endl;
    }
    std::cout << "OpenGL version: " << glGetString(GL_VERSION) << std::endl;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);

    return window;
}
