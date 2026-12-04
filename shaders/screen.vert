#version 330 core

out vec2 fUV;

void main() {
    // Full-screen triangle generated without vertex buffers.
    vec2 p = vec2(
        (gl_VertexID == 1) ? 3.0 : -1.0,
        (gl_VertexID == 2) ? 3.0 : -1.0
    );
    fUV = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
