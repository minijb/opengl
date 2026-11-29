// LearnOpenGL 5.1.transformations: 变换(transform)—— glm 矩阵首次正式登场
//
// 上一课(4.2)画的是"纹丝不动的静态四边形", 本课教会它动起来:
//   顶点着色器多一个 uniform mat4 transform → gl_Position = transform * vec4(aPos, 1.0)
//   CPU 端用 glm 造矩阵(平移/旋转/缩放), 每帧上传给 shader
//
// 本课三大块封装分工(延续 4.2 的既有用法):
//   glm::mat4 + translate/rotate/scale  ← 数学: 构造变换矩阵(列主序, 与 GLSL 对齐)
//   program.setMat4("transform", 矩阵)   ← glUniformMatrix4fv: 把 CPU 矩阵送上 GPU
//   glfwGetTime()                         ← 时间源: 角度随时间增长 → 持续旋转动画
// GLFW 窗口 -> glad -> Program -> Texture2D x2 -> 索引 Mesh -> glm 变换 -> 渲染循环
#include <glad/glad.h>       // 必须在 GLFW 之前
#include <GLFW/glfw3.h>

#include "gl_mesh.hpp"       // Mesh(VAO+VBO+EBO 组合所有权)
#include "gl_program.hpp"    // Program / Shader(GLObject CRTP 派生), setMat4
#include "gl_texture.hpp"    // Texture2D(GLObject CRTP 派生)

#include <glm/glm.hpp>                      // 核心: vec/mat 类型
#include <glm/gtc/matrix_transform.hpp>     // translate / rotate / scale(本课主角)

#include <cstdio>

namespace t = tutorial::gl;   // 命名空间别名(仅本文件作用域)

// CMake 已把 shader/、texture/ 复制到 exe 同级目录
#define SHADER(rel)   SHADER_DIR "/" rel
#define TEXTURE(rel)  TEXTURE_DIR "/" rel

// 四边形: 每顶点 5 个 float(位置 vec3 + uv vec2),
// 与着色器里 location 0 的 aPos、location 1 的 aTexCoord 对应。
// 对比 4.2: 本课去掉了颜色属性 —— 画面颜色全由两张纹理决定。
float vertices[] = {
    // 位置                // uv
     0.5f,  0.5f, 0.0f,   1.0f, 1.0f,   // 右上
     0.5f, -0.5f, 0.0f,   1.0f, 0.0f,   // 右下
    -0.5f, -0.5f, 0.0f,   0.0f, 0.0f,   // 左下
    -0.5f,  0.5f, 0.0f,   0.0f, 1.0f,   // 左上
};
// EBO: 4 个顶点拼出 2 个三角形(共享对角线顶点)。
unsigned int indices[] = {
    0, 1, 3,   // 三角形 1: 右上-右下-左上
    1, 2, 3,   // 三角形 2: 右下-左下-左上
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

    GLFWwindow* window = glfwCreateWindow(800, 600, "5.1.transformations", nullptr, nullptr);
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

    // ---- 3+4. 着色器: 一个工厂调用 = 读文件 + 编译 + 链接 ----
    // 5.1 的 vs 比 4.2 多了 uniform mat4 transform(见文件顶部注释)。
    const auto program = t::Program::fromFiles(
        SHADER("1.getting_started/5.1.transformations/5.1.transform.vs"),
        SHADER("1.getting_started/5.1.transformations/5.1.transform.fs"));
    if (!program) {
        std::fprintf(stderr, "Failed to create shader program\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 5. 纹理(承上): 两张图, 两个单元 ----
    // container.jpg  = JPEG 3 通道 → GL_RGB; awesomeface.png = PNG 4 通道 → GL_RGBA。
    const auto container   = t::Texture2D::fromFile(TEXTURE("1.getting_started/container.jpg"));
    const auto awesomeface = t::Texture2D::fromFile(TEXTURE("1.getting_started/awesomeface.png"));
    if (!container || !awesomeface) {
        std::fprintf(stderr, "Failed to load textures\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 6. Mesh: 索引网格 ----
    // 本课顶点布局变成 5 float/顶点: aPos(3) + aTexCoord(2)。
    const t::Mesh quad{vertices, sizeof(vertices),
        indices, sizeof(indices), GL_UNSIGNED_INT, {
        {0, 3, 5 * sizeof(float), 0},                  // aPos:      3 float, 偏移 0
        {1, 2, 5 * sizeof(float), 3 * sizeof(float)},  // aTexCoord: 2 float, 偏移 3 float
    }};

    // ---- 7. 纹理单元接线(承 4.2)----
    container.bind(0);    // container   → 0 号单元
    awesomeface.bind(1);  // awesomeface → 1 号单元
    program.setInt("texture1", 0);
    program.setInt("texture2", 1);

    // ---- 8. 渲染循环 ----
    while (!glfwWindowShouldClose(window)) {
        processInput(window);

        glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        // ---- 8.1 本课新知识点: 用 glm 造变换矩阵 ----
        // 变换顺序很重要: 矩阵乘法【从右往左】施加到顶点上。
        //   先 translate(移到右下角), 再 rotate(绕 Z 轴旋转)。
        // 写法 T * R: 向量 v 先被 R 旋转, 再被 T 平移 —— 结果 = "在右下角自转"。
        // 若倒过来 R * T, 就变成"绕原点公转"(旋转会把平移量一起甩出去)。
        glm::mat4 transform = glm::mat4(1.0f);                       // 单位矩阵 = 无变换
        transform = glm::translate(transform, glm::vec3(0.5f, -0.5f, 0.0f));
        transform = glm::rotate(transform, (float)glfwGetTime(),     // 角度随时间增长
                                glm::vec3(0.0f, 0.0f, 1.0f));        // 绕 Z 轴旋转

        // ---- 8.2 把矩阵上传给着色器 ----
        // setMat4 内部: use() → 缓存过的 uniform location → glUniformMatrix4fv。
        // GL_FALSE 表示"不要转置"(glm 默认列主序, 与 GLSL 的 mat4 存储一致)。
        program.setMat4("transform", transform);

        quad.draw();   // 内部: bind VAO → glDrawElements(索引路径)

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // ---- 9. 清理: RAII 全自动 ----
    // 析构逆序: quad(VAO → EBO → VBO)→ awesomeface/container → program。
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
