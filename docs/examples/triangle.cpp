#include "window.hpp"
#include "gl_mesh.hpp"
#include "gl_program.hpp"
#include "gl_transform.hpp"

#include <cstdio>
#include <string_view>

namespace gl = tutorial::gl;

constexpr char vertexSource[] = R"glsl(
#version 330 core
layout(location = 0) in vec2 position;
layout(location = 1) in vec3 color;
uniform mat4 model;
out vec3 vertexColor;
void main() {
    gl_Position = model * vec4(position, 0.0, 1.0);
    vertexColor = color;
}
)glsl";

constexpr char fragmentSource[] = R"glsl(
#version 330 core
in vec3 vertexColor;
out vec4 result;
void main() {
    result = vec4(vertexColor, 1.0);
}
)glsl";

int main(int argc, char** argv) {
    const bool check = argc == 2 && std::string_view(argv[1]) == "--check";
    tutorial::GlfwContext glfw;
    if (!glfw) return 1;
    tutorial::Window window{"CG_Lab | Triangle", 640, 640, check};
    if (!window) return 2;

    const gl::Program program{vertexSource, fragmentSource};
    if (!program || program.uniform("model") < 0) return 3;

    constexpr float vertices[] = {
        //   x      y       r     g     b
        -0.75f, -0.5f,    1.f,  0.f,  0.f,
         0.75f, -0.5f,    0.f,  1.f,  0.f,
         0.00f,  0.75f,   0.f,  0.f,  1.f,
    };
    constexpr GLsizei stride = 5 * sizeof(float);
    const gl::Mesh mesh{vertices, sizeof(vertices), {
        {0, 2, stride, 0},
        {1, 3, stride, 2 * sizeof(float)},
    }};

    gl::Transform object;
    program.use();
    program.setMat4("model", object.modelMatrix());
    glClearColor(0.04f, 0.06f, 0.1f, 1.f);

    while (!window.shouldClose()) {
        if (window.keyPressed(GLFW_KEY_ESCAPE)) window.requestClose();
        glClear(GL_COLOR_BUFFER_BIT);
        mesh.draw();

        if (check) {
            // 交换前读回一次后缓冲。正常绘制路径不等待像素回读。
            const auto [w, h] = window.framebufferSize();
            if (w <= 0 || h <= 0) return 4;
            unsigned char rgb[4]{};
            glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgb);
            const GLenum error = glGetError();
            std::printf("Center RGB = %d %d %d, GL error = %u\n",
                        rgb[0], rgb[1], rgb[2], error);
            const auto near = [](int value, int goal) {
                return value >= goal - 4 && value <= goal + 4;
            };
            return error == GL_NO_ERROR && near(rgb[0], 77) &&
                   near(rgb[1], 77) && near(rgb[2], 102) ? 0 : 5;
        }
        window.swapBuffers();
        window.pollEvents();
    }
}
