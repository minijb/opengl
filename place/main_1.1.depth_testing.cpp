// LearnOpenGL 4.1 深度测试。先看重叠处，再按空格交换绘制顺序。
#include "gl_mesh.hpp"
#include "gl_program.hpp"
#include "snapshot.hpp"
#include "window.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <exception>
#include <string>
#include <string_view>

namespace t = tutorial::gl;

namespace {
constexpr float nearPlane = 0.1f;
constexpr float farPlane = 6.0f;
bool blueFirst = false;
bool crossed = false;
bool showDepth = false;

void updateTitle(GLFWwindow* window) {
    std::string title = showDepth ? "左：原始深度   |   右：线性深度（两侧均开启测试）"
                                  : "左：关闭深度测试   |   右：开启 GL_LESS";
    title += blueFirst ? "    蓝 → 橙" : "    橙 → 蓝";
    title += crossed ? "（相交）" : "（平行）";
    title += "    空格 换序    X 相交/平行    D 深度/颜色    Esc 退出";
    glfwSetWindowTitle(window, title.c_str());
}

void keyCallback(GLFWwindow* window, int key, int, int action, int) {
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_SPACE) blueFirst = !blueFirst;
    if (key == GLFW_KEY_X) crossed = !crossed;
    if (key == GLFW_KEY_D) showDepth = !showDepth;
    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(window, GLFW_TRUE);
    updateTitle(window);
}
} // namespace

int main(int argc, char** argv) try {
    // 也可用 --snapshot [--reverse] [--cross] [--depth] 保存指定状态。
    bool capture = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--snapshot") capture = true;
        if (arg == "--reverse") blueFirst = true;
        if (arg == "--cross") crossed = true;
        if (arg == "--depth") showDepth = true;
    }

    tutorial::GlfwContext context;
    if (!context) return 1;
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    tutorial::Window window{"Depth testing", 1200, 560, capture};
    if (!window) return 1;
    updateTitle(window.get());
    glfwSetKeyCallback(window.get(), keyCallback);

    const auto program = t::Program::fromFiles(
        SHADER_DIR "/4.advanced_opengl/1.1.depth_testing/1.1.depth_testing.vs",
        SHADER_DIR "/4.advanced_opengl/1.1.depth_testing/compare.fs");
    if (!program) return 1;

    // 同一个正方形画四次。每个顶点包含位置和 UV。
    constexpr float vertices[] = {
        -1, -1, 0,   0, 0,
         1, -1, 0,   1, 0,
        -1,  1, 0,   0, 1,
         1,  1, 0,   1, 1,
    };
    const t::Mesh card{vertices, sizeof(vertices), {
        {0, 3, 5 * sizeof(float), 0},
        {1, 2, 5 * sizeof(float), 3 * sizeof(float)},
    }};
    program.use();
    program.setMat4("view", glm::mat4(1.0f)); // 相机在原点，朝 -Z 看
    program.setFloat("nearPlane", nearPlane);
    program.setFloat("farPlane", farPlane);

    glClearColor(0.06f, 0.09f, 0.14f, 1.0f);
    glClearDepth(1.0);     // 深度缓冲初始为最远值
    glDepthFunc(GL_LESS);  // 新片段深度 < 已存深度才通过

    while (!window.shouldClose()) {
        const auto [width, height] = window.framebufferSize();
        const int half = width / 2;
        if (half > 0 && height > 0) {
            // 两个视口不重叠。glClear 不受 glViewport 限制，每帧清一次即可。
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            program.setMat4("projection", glm::perspective(
                glm::radians(55.0f), float(half) / height, nearPlane, farPlane));

            // 平行时橙近蓝远。相交时两张卡片分别绕 Y 轴旋转，左右远近互换。
            auto orange = glm::translate(glm::mat4(1), glm::vec3(-0.36f, -0.16f, -2.7f));
            auto blue = glm::translate(glm::mat4(1), glm::vec3(0.62f, 0.35f, -4.1f));
            if (crossed) {
                orange = glm::translate(glm::mat4(1), {-0.22f, -0.16f, -3.2f});
                blue = glm::translate(glm::mat4(1), {0.22f, 0.16f, -3.2f});
                orange = glm::rotate(orange, glm::radians(40.0f), {0, 1, 0});
                blue = glm::rotate(blue, glm::radians(-40.0f), {0, 1, 0});
            }

            auto drawCard = [&](bool isBlue) {
                program.setMat4("model", isBlue ? blue : orange);
                program.setVec3("color", isBlue ? glm::vec3(0.10f, 0.61f, 0.94f)
                                                : glm::vec3(1.00f, 0.46f, 0.16f));
                card.draw(GL_TRIANGLE_STRIP);
            };
            auto drawBoth = [&] {
                drawCard(blueFirst);
                drawCard(!blueFirst);
            };

            // 实验核心：两边的几何、投影、绘制顺序完全相同。
            // 颜色模式左侧关闭测试，后画的片段直接覆盖先画的颜色。
            glViewport(0, 0, half, height);
            if (showDepth) glEnable(GL_DEPTH_TEST);
            else           glDisable(GL_DEPTH_TEST);
            program.setInt("mode", showDepth ? 1 : 0);
            drawBoth();

            // 右侧始终开启深度测试，只有更近的片段能更新颜色和深度。
            glViewport(width - half, 0, half, height);
            glEnable(GL_DEPTH_TEST);
            program.setInt("mode", showDepth ? 2 : 0);
            drawBoth();

            if (capture) {
                tutorial::saveSnapshot("depth.ppm", width, height);
                break;
            }
            window.swapBuffers();
        }
        // 场景静止，有按键、缩放等事件时才需要重画。
        glfwWaitEvents();
    }
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "CG_Lab: %s\n", e.what());
    return 1;
}
