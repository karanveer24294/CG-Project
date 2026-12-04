#include "mesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {

constexpr float kPi = 3.14159265358979323846f;

Mesh uploadMesh(const std::vector<Vertex>& vertices,
                const std::vector<unsigned int>& indices) {
    Mesh mesh;
    mesh.vertexCount = static_cast<GLsizei>(vertices.size());
    mesh.indexCount = static_cast<GLsizei>(indices.size());

    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);
    glGenBuffers(1, &mesh.ebo);

    glBindVertexArray(mesh.vao);

    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(indices.size() * sizeof(unsigned int)),
                 indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, uv)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return mesh;
}

} // namespace

void Mesh::draw() const {
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void Mesh::destroy() {
    if (ebo) glDeleteBuffers(1, &ebo);
    if (vbo) glDeleteBuffers(1, &vbo);
    if (vao) glDeleteVertexArrays(1, &vao);
    ebo = vbo = vao = 0;
    indexCount = vertexCount = 0;
}

Mesh createSphere(float radius, int stacks, int slices) {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    vertices.reserve(static_cast<size_t>((stacks + 1) * (slices + 1)));

    for (int i = 0; i <= stacks; ++i) {
        float v = static_cast<float>(i) / static_cast<float>(stacks);
        float theta = v * kPi;
        float sinTheta = std::sin(theta);
        float cosTheta = std::cos(theta);

        for (int j = 0; j <= slices; ++j) {
            float u = static_cast<float>(j) / static_cast<float>(slices);
            float phi = u * 2.0f * kPi;

            glm::vec3 n(sinTheta * std::cos(phi), cosTheta,
                        sinTheta * std::sin(phi));
            Vertex vertex;
            vertex.position = radius * n;
            vertex.normal = n;
            vertex.uv = glm::vec2(u, 1.0f - v);
            vertices.push_back(vertex);
        }
    }

    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < slices; ++j) {
            unsigned int a = static_cast<unsigned int>(i * (slices + 1) + j);
            unsigned int b = a + static_cast<unsigned int>(slices + 1);
            unsigned int c = a + 1;
            unsigned int d = b + 1;

            indices.push_back(a);
            indices.push_back(c);
            indices.push_back(b);
            indices.push_back(b);
            indices.push_back(c);
            indices.push_back(d);
        }
    }

    return uploadMesh(vertices, indices);
}

Mesh createCube(float h) {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;

    const glm::vec3 normals[6] = {
        { 0,  0,  1}, { 0,  0, -1},
        {-1,  0,  0}, { 1,  0,  0},
        { 0,  1,  0}, { 0, -1,  0}
    };

    const glm::vec3 corners[6][4] = {
        {{-h, -h,  h}, { h, -h,  h}, { h,  h,  h}, {-h,  h,  h}},
        {{ h, -h, -h}, {-h, -h, -h}, {-h,  h, -h}, { h,  h, -h}},
        {{-h, -h, -h}, {-h, -h,  h}, {-h,  h,  h}, {-h,  h, -h}},
        {{ h, -h,  h}, { h, -h, -h}, { h,  h, -h}, { h,  h,  h}},
        {{-h,  h,  h}, { h,  h,  h}, { h,  h, -h}, {-h,  h, -h}},
        {{-h, -h, -h}, { h, -h, -h}, { h, -h,  h}, {-h, -h,  h}}
    };

    const glm::vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};

    for (int face = 0; face < 6; ++face) {
        unsigned int base = static_cast<unsigned int>(vertices.size());
        for (int k = 0; k < 4; ++k) {
            vertices.push_back({corners[face][k], normals[face], uvs[k]});
        }
        indices.push_back(base + 0);
        indices.push_back(base + 1);
        indices.push_back(base + 2);
        indices.push_back(base + 0);
        indices.push_back(base + 2);
        indices.push_back(base + 3);
    }

    return uploadMesh(vertices, indices);
}

Mesh createPlane(float size, int subdivisions) {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    int n = std::max(subdivisions, 1);

    for (int z = 0; z <= n; ++z) {
        for (int x = 0; x <= n; ++x) {
            float u = static_cast<float>(x) / static_cast<float>(n);
            float v = static_cast<float>(z) / static_cast<float>(n);
            Vertex vertex;
            vertex.position = glm::vec3((u - 0.5f) * size, 0.0f, (v - 0.5f) * size);
            vertex.normal = glm::vec3(0, 1, 0);
            vertex.uv = glm::vec2(u, v);
            vertices.push_back(vertex);
        }
    }

    for (int z = 0; z < n; ++z) {
        for (int x = 0; x < n; ++x) {
            unsigned int a = static_cast<unsigned int>(z * (n + 1) + x);
            unsigned int b = a + static_cast<unsigned int>(n + 1);
            indices.push_back(a);
            indices.push_back(b);
            indices.push_back(a + 1);
            indices.push_back(b);
            indices.push_back(b + 1);
            indices.push_back(a + 1);
        }
    }

    return uploadMesh(vertices, indices);
}

Mesh createTerrainGrid(float size, int resolution) {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    int n = std::max(resolution, 2);
    vertices.reserve(static_cast<size_t>((n + 1) * (n + 1)));

    for (int z = 0; z <= n; ++z) {
        for (int x = 0; x <= n; ++x) {
            float u = static_cast<float>(x) / static_cast<float>(n);
            float v = static_cast<float>(z) / static_cast<float>(n);
            Vertex vertex;
            vertex.position = glm::vec3((u - 0.5f) * size, 0.0f, (v - 0.5f) * size);
            vertex.normal = glm::vec3(0, 1, 0);
            vertex.uv = glm::vec2(u, v);
            vertices.push_back(vertex);
        }
    }

    for (int z = 0; z < n; ++z) {
        for (int x = 0; x < n; ++x) {
            unsigned int a = static_cast<unsigned int>(z * (n + 1) + x);
            unsigned int b = a + static_cast<unsigned int>(n + 1);
            indices.push_back(a);
            indices.push_back(b);
            indices.push_back(a + 1);
            indices.push_back(b);
            indices.push_back(b + 1);
            indices.push_back(a + 1);
        }
    }

    return uploadMesh(vertices, indices);
}
