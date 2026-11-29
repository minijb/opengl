// LearnOpenGL 7.3.camera_mouse_zoom: 鼠标视角 + 滚轮缩放摄像机(FPS 式自由镜头)
//
// 承 6.3 的场景(10 个立方体 + 深度测试), 把"自动绕圈"的摄像机换成自由摄像机:
//   WASD           ← 前后左右平移(用 deltaTime 保证不同帧率下速度一致, 承 7.2)
//   鼠标移动        ← 偏航(yaw)/俯仰(pitch), 像 FPS 那样转向(本课新增)
//   滚轮            ← 缩放(fov 视角), 近大远小由透视投影自然给出(本课新增)
//
// 摄像机仍是"散装全局变量"而非 Camera 类 —— 7.4 才收进类里。
// 核心公式(欧拉角 → 方向向量):
//   front.x = cos(yaw)·cos(pitch)     yaw   初始 -90°: 让初始 front = (0,0,-1) 朝 -Z
//   front.y = sin(pitch)              pitch 抬头/低头, 夹在 ±89° 防翻转
//   front.z = sin(yaw)·cos(pitch)
//   view = lookAt(cameraPos, cameraPos + front, up)
// 平移的"左右"用叉乘 cross(front, up) 得到垂直于视线、平行地面的方向。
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

// ============================================================================
// 摄像机状态(散装全局变量; 7.4 会把这堆收进 Camera 类)
// ============================================================================
glm::vec3 cameraPos   = glm::vec3(0.0f, 0.0f, 3.0f);   // 眼睛位置
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);  // 视线方向(单位向量)
glm::vec3 cameraUp    = glm::vec3(0.0f, 1.0f, 0.0f);   // 世界"上"

float yaw   = -90.0f;   // 偏航: 左右转; 初始 -90° → front 朝 -Z(见文件头注释)
float pitch = 0.0f;     // 俯仰: 抬头/低头
float fov   = 45.0f;    // 垂直视角(度), 滚轮改它实现缩放

bool  firstMouse = true;          // 首次收到鼠标坐标时, 只记下位置不算偏移(防跳变)
float lastX = 400.0f, lastY = 300.0f;

// 帧时间(承 7.2): 用 deltaTime 乘速度, 帧率越高每帧走得越少, 速度恒定
float deltaTime = 0.0f;
float lastFrame = 0.0f;

// ---- 键盘: 平移(方向见文件头注释)---------------------------------------
void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    // 每秒 2.5 个世界单位; 乘 deltaTime → "每帧移动量"与帧率解耦
    const float cameraSpeed = 2.5f * deltaTime;
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        cameraPos += cameraSpeed * cameraFront;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        cameraPos -= cameraSpeed * cameraFront;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        cameraPos -= glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        cameraPos += glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
}

// ---- 鼠标: 转向(yaw/pitch)-----------------------------------------------
void mouseCallback(GLFWwindow* /*window*/, double xposIn, double yposIn)
{
    const float xpos = static_cast<float>(xposIn);
    const float ypos = static_cast<float>(yposIn);

    if (firstMouse) {           // 第一次: 只校准基准点, 否则会有一个大跳变
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
    }

    // 偏移量 = 当前 - 上次; y 用 lastY - ypos 因为窗口 y 向下、相机 pitch 向上为正
    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;
    lastX = xpos;
    lastY = ypos;

    const float sensitivity = 0.1f;   // 灵敏度: 鼠标移 1 像素转 0.1°
    xoffset *= sensitivity;
    yoffset *= sensitivity;

    yaw   += xoffset;
    pitch += yoffset;

    // pitch 夹在 ±89°: 到 90° 视线会与"上"平行, lookAt 的叉乘退化 → 画面翻转
    if (pitch >  89.0f) pitch =  89.0f;
    if (pitch < -89.0f) pitch = -89.0f;

    glm::vec3 front;
    front.x = std::cos(glm::radians(yaw)) * std::cos(glm::radians(pitch));
    front.y = std::sin(glm::radians(pitch));
    front.z = std::sin(glm::radians(yaw)) * std::cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

// ---- 滚轮: 缩放(fov)------------------------------------------------------
void scrollCallback(GLFWwindow* /*window*/, double /*xoffset*/, double yoffset)
{
    fov -= static_cast<float>(yoffset);   // 上滚 yoffset>0 → fov 变小 → 放大
    if (fov <  1.0f) fov =  1.0f;         // 防除零/负视锥
    if (fov > 45.0f) fov = 45.0f;
}

void framebufferSizeCallback(GLFWwindow* /*window*/, int width, int height)
{
    glViewport(0, 0, width, height);
}

int main()
{
    // ---- 1. GLFW 初始化 + 创建窗口 ----
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(800, 600, "7.3.camera_mouse_zoom", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "Failed to create GLFW window\n");
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);

    // ---- 1.5 鼠标输入接线(本课新增)----
    // CURSOR_DISABLED: 隐藏并"捕获"光标, 鼠标移动不再出窗而是驱动视角。
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSetScrollCallback(window, scrollCallback);

    // ---- 2. glad: 加载 OpenGL 函数指针 ----
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to initialize GLAD\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 3+4. 着色器 ----
    const auto program = t::Program::fromFiles(
        SHADER("1.getting_started/7.3.camera_mouse_zoom/7.3.camera.vs"),
        SHADER("1.getting_started/7.3.camera_mouse_zoom/7.3.camera.fs"));
    if (!program) {
        std::fprintf(stderr, "Failed to create shader program\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 5. 纹理 ----
    const auto container   = t::Texture2D::fromFile(TEXTURE("1.getting_started/container.jpg"));
    const auto awesomeface = t::Texture2D::fromFile(TEXTURE("1.getting_started/awesomeface.png"));
    if (!container || !awesomeface) {
        std::fprintf(stderr, "Failed to load textures\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 6. Mesh: 非索引立方体 ----
    const t::Mesh cube{vertices, sizeof(vertices), {
        {0, 3, 5 * sizeof(float), 0},                  // aPos:      3 float
        {1, 2, 5 * sizeof(float), 3 * sizeof(float)},  // aTexCoord: 2 float
    }};

    // ---- 7. 纹理单元接线 ----
    container.bind(0);
    awesomeface.bind(1);
    program.setInt("texture1", 0);
    program.setInt("texture2", 1);

    // ---- 8. 深度测试 ----
    glEnable(GL_DEPTH_TEST);

    // ---- 9. 渲染循环 ----
    while (!glfwWindowShouldClose(window)) {
        // 每帧时间: 上一帧到本帧的秒数, 供 processInput 做帧率无关移动
        const float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // projection: fov 会被滚轮改动 → 每帧重算(宽高比也随窗口即时更新)
        int fbWidth = 0, fbHeight = 0;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        glm::mat4 projection = glm::perspective(
            glm::radians(fov),
            fbHeight ? (float)fbWidth / (float)fbHeight : 1.0f,
            0.1f, 100.0f);

        // view: 由键盘(位置)+ 鼠标(方向)实时算出
        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);

        program.setMat4("projection", projection);
        program.setMat4("view", view);

        // 逐个立方体: 各自 model 矩阵
        for (std::size_t i = 0; i < sizeof(cubePositions) / sizeof(cubePositions[0]); ++i) {
            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, cubePositions[i]);
            const float angle = 20.0f * (float)i;
            model = glm::rotate(model, glm::radians(angle), glm::vec3(1.0f, 0.3f, 0.5f));
            program.setMat4("model", model);

            cube.draw();
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // ---- 10. 清理: RAII 全自动 ----
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
