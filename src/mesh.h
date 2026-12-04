#pragma once

#include "utils.h"

#include <glm/glm.hpp>
#include <vector>

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

struct Mesh {
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ebo = 0;
    GLsizei indexCount = 0;
    GLsizei vertexCount = 0;

    void draw() const;
    void destroy();
};

Mesh createSphere(float radius = 1.0f, int stacks = 64, int slices = 96);
Mesh createCube(float halfExtent = 1.0f);
Mesh createPlane(float size = 30.0f, int subdivisions = 1);
Mesh createTerrainGrid(float size = 24.0f, int resolution = 256);
