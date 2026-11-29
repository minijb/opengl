// LearnOpenGL 6.3.coordinate_systems_multiple: 坐标系统 × 多个立方体
//
// 从 5.1 的"2D 单四边形 + 一个 transform"升级到真正的 3D:
//   model / view / projection 三矩阵分工(MVP), 10 个立方体各有一个 model 矩阵
//   深度测试(glEnable(GL_DEPTH_TEST)) —— 没有它远处的面会画到近处的面上
//   环绕摄像机(glm::lookAt 的 eye 绕 Y 轴画圆, 全程看向原点)
//
// 三矩阵各自含义(本课核心, 顶点着色器里连乘):
//   model      ← 把每个立方体从"局部坐标"摆到"世界坐标"的哪个位置/朝向
//   view       ← 把整个世界装进"摄像机坐标系"(lookAt: 眼位置 → 看哪里 → 上方向)
//   projection ← 透视投影: 近大远小, 把视锥压进 NDC(glm::perspective)
//   gl_Position = projection * view * model * vec4(aPos, 1.0)
//
// 对比 5.1: 那时只有一个 transform 干了 model+view+projection 三件事;
// 本课把它们拆开, 让"每个物体动"与"摄像机动"互相独立。
#include <glad/glad.h>       // 必须在 GLFW 之前
#include <GLFW/glfw3.h>

#include "gl_mesh.hpp"       // Mesh(VAO+VBO+EBO 组合所有权)
#include "gl_program.hpp"    // Program / Shader(GLObject CRTP 派生), setMat4
#include "gl_texture.hpp"    // Texture2D(GLObject CRTP 派生)

#include <glm/glm.hpp>                      // 核心: vec/mat 类型
#include <glm/gtc/matrix_transform.hpp>     // translate / rotate / perspective / lookAt

#include <cmath>
#include <cstddef>
#include <cstdio>

namespace t = tutorial::gl;   // 命名空间别名(仅本文件作用域)

// CMake 已把 shader/、texture/ 复制到 exe 同级目录
#define SHADER(rel)   SHADER_DIR "/" rel
#define TEXTURE(rel)  TEXTURE_DIR "/" rel

// 立方体: 36 个顶点(6 面 × 每面 2 个三角形), 每顶点 5 个 float(位置 vec3 + uv vec2)。
// 为什么不用 EBO 共享到 8 个顶点? 因为同一位置在不同面上要贴不同的 uv
// (顶面/底面的 uv 与侧面冲突), 无法共享; 于是干脆每面独立 6 顶点。
float vertices[] = {
    // ---- 后面 (z = -0.5) ----
    -0.5f, -0.5f, -0.5f,   0.0f, 0.0f,
     0.5f, -0.5f, -0.5f,   1.0f, 0.0f,
     0.5f,  0.5f, -0.5f,   1.0f, 1.0f,
     0.5f,  0.5f, -0.5f,   1.0f, 1.0f,
    -0.5f,  0.5f, -0.5f,   0.0f, 1.0f,
    -0.5f, -0.5f, -0.5f,   0.0f, 0.0f,
    // ---- 前面 (z = +0.5) ----
    -0.5f, -0.5f,  0.5f,   0.0f, 0.0f,
     0.5f, -0.5f,  0.5f,   1.0f, 0.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 1.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 1.0f,
    -0.5f,  0.5f,  0.5f,   0.0f, 1.0f,
    -0.5f, -0.5f,  0.5f,   0.0f, 0.0f,
    // ---- 左面 (x = -0.5) ----
    -0.5f,  0.5f,  0.5f,   1.0f, 0.0f,
    -0.5f,  0.5f, -0.5f,   1.0f, 1.0f,
    -0.5f, -0.5f, -0.5f,   0.0f, 1.0f,
    -0.5f, -0.5f, -0.5f,   0.0f, 1.0f,
    -0.5f, -0.5f,  0.5f,   0.0f, 0.0f,
    -0.5f,  0.5f,  0.5f,   1.0f, 0.0f,
    // ---- 右面 (x = +0.5) ----
     0.5f,  0.5f,  0.5f,   1.0f, 0.0f,
     0.5f,  0.5f, -0.5f,   1.0f, 1.0f,
     0.5f, -0.5f, -0.5f,   0.0f, 1.0f,
     0.5f, -0.5f, -0.5f,   0.0f, 1.0f,
     0.5f, -0.5f,  0.5f,   0.0f, 0.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 0.0f,
    // ---- 底面 (y = -0.5) ----
    -0.5f, -0.5f, -0.5f,   0.0f, 1.0f,
     0.5f, -0.5f, -0.5f,   1.0f, 1.0f,
     0.5f, -0.5f,  0.5f,   1.0f, 0.0f,
     0.5f, -0.5f,  0.5f,   1.0f, 0.0f,
    -0.5f, -0.5f,  0.5f,   0.0f, 0.0f,
    -0.5f, -0.5f, -0.5f,   0.0f, 1.0f,
    // ---- 顶面 (y = +0.5) ----
    -0.5f,  0.5f, -0.5f,   0.0f, 1.0f,
     0.5f,  0.5f, -0.5f,   1.0f, 1.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 0.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 0.0f,
    -0.5f,  0.5f,  0.5f,   0.0f, 0.0f,
    -0.5f,  0.5f, -0.5f,   0.0f, 1.0f,
};

// 10 个立方体在世界空间里的摆放位置(教程原文)。
glm::vec3 cubePositions[] = {
    glm::vec3( 0.0f,  0.0f,  0.0f),
    glm::vec3( 2.0f,  5.0f, -15.0f),
    glm::vec3(-1.5f, -2.2f, -2.5f),
    glm::vec3(-3.8f, -2.0f, -12.3f),
    glm::vec3( 2.4f, -0.4f, -3.5f),
    glm::vec3(-1.7f,  3.0f, -7.5f),
    glm::vec3( 1.3f, -2.0f, -2.5f),
    glm::vec3( 1.5f,  2.0f, -2.5f),
    glm::vec3( 1.5f,  0.2f, -1.5f),
    glm::vec3(-1.3f,  1.0f, -1.5f),
};

void framebufferSizeCallback(GLFWwindow* /*window*/, int width, int height)
{
    glViewport(0, 0, width, height);
}

void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
}

int main()
{
    // ---- 1. GLFW 初始化 + 创建窗口 ----
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(800, 600, "6.3.coordinate_systems_multiple", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "Failed to create GLFW window\n");
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);      // 有上下文后才能调 gl* 函数
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);

    // ---- 2. glad: 加载 OpenGL 函数指针 ----
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to initialize GLAD\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 3+4. 着色器: 6.3 vs 用 model/view/projection 三个 uniform ----
    const auto program = t::Program::fromFiles(
        SHADER("1.getting_started/6.3.coordinate_systems_multiple/6.3.coordinate_systems.vs"),
        SHADER("1.getting_started/6.3.coordinate_systems_multiple/6.3.coordinate_systems.fs"));
    if (!program) {
        std::fprintf(stderr, "Failed to create shader program\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 5. 纹理: 两张图, 两个单元(承 4.2/5.1)----
    const auto container   = t::Texture2D::fromFile(TEXTURE("1.getting_started/container.jpg"));
    const auto awesomeface = t::Texture2D::fromFile(TEXTURE("1.getting_started/awesomeface.png"));
    if (!container || !awesomeface) {
        std::fprintf(stderr, "Failed to load textures\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 6. Mesh: 非索引立方体(36 顶点, glDrawArrays 路径)----
    const t::Mesh cube{vertices, sizeof(vertices), {
        {0, 3, 5 * sizeof(float), 0},                  // aPos:      3 float, 偏移 0
        {1, 2, 5 * sizeof(float), 3 * sizeof(float)},  // aTexCoord: 2 float, 偏移 3 float
    }};

    // ---- 7. 纹理单元接线 ----
    container.bind(0);
    awesomeface.bind(1);
    program.setInt("texture1", 0);
    program.setInt("texture2", 1);

    // ---- 8. 深度测试(3D 必开, 本课新知识点)----
    // 每个像素带一个 depth 值(离摄像机多远); 画新的片元时先比深度,
    // 更近的才覆盖更远的 —— 否则绘制顺序决定遮挡, 远处面会糊到近处面上。
    glEnable(GL_DEPTH_TEST);

    // ---- 9. 渲染循环 ----
    while (!glfwWindowShouldClose(window)) {
        processInput(window);

        // 除了颜色缓冲, 每帧还要清深度缓冲(否则上一帧的 depth 会污染本帧)。
        glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // ---- 9.1 view: 摄像机绕 Y 轴画圆, 始终看向原点 ----
        const float radius = 10.0f;
        const float camX = std::sin((float)glfwGetTime()) * radius;
        const float camZ = std::cos((float)glfwGetTime()) * radius;
        glm::mat4 view = glm::lookAt(
            glm::vec3(camX, 0.0f, camZ),      // eye: 摄像机在哪
            glm::vec3(0.0f, 0.0f, 0.0f),      // center: 看向原点
            glm::vec3(0.0f, 1.0f, 0.0f));     // up: 世界"上"是 +Y

        // ---- 9.2 projection: 透视投影(近大远小)----
        // fov 45° = 垂直方向视角; 宽高比必须用【当前帧的帧缓冲尺寸】,
        // 窗口被拖拽后才会即时重算(而不是写死 800/600)。
        int fbWidth = 0, fbHeight = 0;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        glm::mat4 projection = glm::perspective(
            glm::radians(45.0f),
            fbHeight ? (float)fbWidth / (float)fbHeight : 1.0f,
            0.1f, 100.0f);                    // 近平面 0.1, 远平面 100

        // view/projection 每帧不变(摄像机在动所以 view 其实每帧变), 只传一次即可
        program.setMat4("view", view);
        program.setMat4("projection", projection);

        // ---- 9.3 逐个立方体: 每个都有自己的 model 矩阵 ----
        for (std::size_t i = 0; i < sizeof(cubePositions) / sizeof(cubePositions[0]); ++i) {
            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, cubePositions[i]);          // 摆到世界位置
            const float angle = 20.0f * (float)i;                     // 每个转不同角度
            model = glm::rotate(model, glm::radians(angle),
                                glm::vec3(1.0f, 0.3f, 0.5f));         // 绕一倾斜轴旋转
            program.setMat4("model", model);

            cube.draw();   // 36 顶点非索引: glDrawArrays(GL_TRIANGLES, 0, 36)
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // ---- 10. 清理: RAII 全自动 ----
    // 析构逆序: cube(VAO → VBO)→ awesomeface/container → program。
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
