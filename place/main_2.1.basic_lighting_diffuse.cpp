// LearnOpenGL 2.1.basic_lighting_diffuse: 基础光照 —— 环境光 + 漫反射
//
// 上一章(坐标系统/摄像机)只是把颜色或纹理贴上去, 本课第一次"算光":
//   法线 Normal   ← 新顶点属性: 每个顶点指向"面外"的方向, 漫反射全靠它
//   环境光 ambient = 常数 × lightColor              (背光面也不至于全黑)
//   漫反射 diffuse = max(dot(N, L), 0) × lightColor  (越正对光源越亮)
//   两个着色器程序: 一个画"被照的立方体", 一个画"发光的灯泡立方体"
//
// 漫反射核心(片段着色器里, N/L 都是单位向量):
//   lightDir = normalize(lightPos - FragPos)          // 顶点 → 光源 的方向
//   diff     = max(dot(normalize(Normal), lightDir), 0)  // 夹角越小越亮, 背光归 0
//   result   = (ambient + diffuse) * objectColor
//
// 注意: 本课立方体的 model 是单位矩阵(不旋转), 所以法线不用乘 normal matrix;
// 物体一旦非均匀缩放/旋转, 法线变换是另一回事(后续章节会处理)。
//
// 摄像机沿用 7.3 的 FPS 自由镜头(WASD + 鼠标 + 滚轮), 方便绕到侧面/背面看漫反射变化。
#include <glad/glad.h>       // 必须在 GLFW 之前
#include <GLFW/glfw3.h>

#include "gl_mesh.hpp"       // Mesh(VAO+VBO+EBO 组合所有权)
#include "gl_program.hpp"    // Program / Shader(GLObject CRTP 派生), setMat4/setVec3

#include <glm/glm.hpp>                      // 核心: vec/mat 类型
#include <glm/gtc/matrix_transform.hpp>     // translate / scale / perspective / lookAt

#include <cmath>
#include <cstdio>

namespace t = tutorial::gl;   // 命名空间别名(仅本文件作用域)

// CMake 已把 shader/ 复制到 exe 同级目录
#define SHADER(rel)   SHADER_DIR "/" rel

// 立方体: 36 个顶点(6 面 × 每面 2 个三角形), 每顶点 6 个 float(位置 vec3 + 法线 vec3)。
// 同一面上 3 个顶点的法线相同(都指向面外), 所以 36 个顶点不是 8 个 —— 每个面要贴自己的法线。
float vertices[] = {
    // ---- 后面 (法线 -Z) ----
    -0.5f, -0.5f, -0.5f,   0.0f,  0.0f, -1.0f,
     0.5f, -0.5f, -0.5f,   0.0f,  0.0f, -1.0f,
     0.5f,  0.5f, -0.5f,   0.0f,  0.0f, -1.0f,
     0.5f,  0.5f, -0.5f,   0.0f,  0.0f, -1.0f,
    -0.5f,  0.5f, -0.5f,   0.0f,  0.0f, -1.0f,
    -0.5f, -0.5f, -0.5f,   0.0f,  0.0f, -1.0f,
    // ---- 前面 (法线 +Z) ----
    -0.5f, -0.5f,  0.5f,   0.0f,  0.0f,  1.0f,
     0.5f, -0.5f,  0.5f,   0.0f,  0.0f,  1.0f,
     0.5f,  0.5f,  0.5f,   0.0f,  0.0f,  1.0f,
     0.5f,  0.5f,  0.5f,   0.0f,  0.0f,  1.0f,
    -0.5f,  0.5f,  0.5f,   0.0f,  0.0f,  1.0f,
    -0.5f, -0.5f,  0.5f,   0.0f,  0.0f,  1.0f,
    // ---- 左面 (法线 -X) ----
    -0.5f,  0.5f,  0.5f,  -1.0f,  0.0f,  0.0f,
    -0.5f,  0.5f, -0.5f,  -1.0f,  0.0f,  0.0f,
    -0.5f, -0.5f, -0.5f,  -1.0f,  0.0f,  0.0f,
    -0.5f, -0.5f, -0.5f,  -1.0f,  0.0f,  0.0f,
    -0.5f, -0.5f,  0.5f,  -1.0f,  0.0f,  0.0f,
    -0.5f,  0.5f,  0.5f,  -1.0f,  0.0f,  0.0f,
    // ---- 右面 (法线 +X) ----
     0.5f,  0.5f,  0.5f,   1.0f,  0.0f,  0.0f,
     0.5f,  0.5f, -0.5f,   1.0f,  0.0f,  0.0f,
     0.5f, -0.5f, -0.5f,   1.0f,  0.0f,  0.0f,
     0.5f, -0.5f, -0.5f,   1.0f,  0.0f,  0.0f,
     0.5f, -0.5f,  0.5f,   1.0f,  0.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   1.0f,  0.0f,  0.0f,
    // ---- 底面 (法线 -Y) ----
    -0.5f, -0.5f, -0.5f,   0.0f, -1.0f,  0.0f,
     0.5f, -0.5f, -0.5f,   0.0f, -1.0f,  0.0f,
     0.5f, -0.5f,  0.5f,   0.0f, -1.0f,  0.0f,
     0.5f, -0.5f,  0.5f,   0.0f, -1.0f,  0.0f,
    -0.5f, -0.5f,  0.5f,   0.0f, -1.0f,  0.0f,
    -0.5f, -0.5f, -0.5f,   0.0f, -1.0f,  0.0f,
    // ---- 顶面 (法线 +Y) ----
    -0.5f,  0.5f, -0.5f,   0.0f,  1.0f,  0.0f,
     0.5f,  0.5f, -0.5f,   0.0f,  1.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   0.0f,  1.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   0.0f,  1.0f,  0.0f,
    -0.5f,  0.5f,  0.5f,   0.0f,  1.0f,  0.0f,
    -0.5f,  0.5f, -0.5f,   0.0f,  1.0f,  0.0f,
};

// ============================================================================
// 摄像机状态(FPS 自由镜头, 承 7.3; 7.4 会收进 Camera 类)
// ============================================================================
glm::vec3 cameraPos   = glm::vec3(0.0f, 0.0f, 3.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp    = glm::vec3(0.0f, 1.0f, 0.0f);

float yaw   = -90.0f;
float pitch = 0.0f;
float fov   = 45.0f;

bool  firstMouse = true;
float lastX = 400.0f, lastY = 300.0f;

float deltaTime = 0.0f;
float lastFrame = 0.0f;

void framebufferSizeCallback(GLFWwindow* /*window*/, int width, int height)
{
    glViewport(0, 0, width, height);
}

void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    const float cameraSpeed = 2.5f * deltaTime;   // 帧率无关移动
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        cameraPos += cameraSpeed * cameraFront;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        cameraPos -= cameraSpeed * cameraFront;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        cameraPos -= glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        cameraPos += glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
}

void mouseCallback(GLFWwindow* /*window*/, double xposIn, double yposIn)
{
    const float xpos = static_cast<float>(xposIn);
    const float ypos = static_cast<float>(yposIn);

    if (firstMouse) {
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
    }

    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;   // 窗口 y 向下、pitch 向上为正
    lastX = xpos;
    lastY = ypos;

    const float sensitivity = 0.1f;
    xoffset *= sensitivity;
    yoffset *= sensitivity;

    yaw   += xoffset;
    pitch += yoffset;
    if (pitch >  89.0f) pitch =  89.0f;
    if (pitch < -89.0f) pitch = -89.0f;

    glm::vec3 front;
    front.x = std::cos(glm::radians(yaw)) * std::cos(glm::radians(pitch));
    front.y = std::sin(glm::radians(pitch));
    front.z = std::sin(glm::radians(yaw)) * std::cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

void scrollCallback(GLFWwindow* /*window*/, double /*xoffset*/, double yoffset)
{
    fov -= static_cast<float>(yoffset);
    if (fov <  1.0f) fov =  1.0f;
    if (fov > 45.0f) fov = 45.0f;
}

int main()
{
    // ---- 1. GLFW 初始化 + 创建窗口 ----
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(800, 600, "2.1.basic_lighting_diffuse", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "Failed to create GLFW window\n");
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);

    // ---- 2. glad: 加载 OpenGL 函数指针 ----
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to initialize GLAD\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 3+4. 两个着色器程序(本课新结构)----
    // 一个画被照亮的立方体(带光照计算), 一个画灯泡立方体(纯白, 不做光照)。
    const auto lightingProgram = t::Program::fromFiles(
        SHADER("2.lighting/2.1.basic_lighting_diffuse/2.1.basic_lighting.vs"),
        SHADER("2.lighting/2.1.basic_lighting_diffuse/2.1.basic_lighting.fs"));
    const auto lightCubeProgram = t::Program::fromFiles(
        SHADER("2.lighting/2.1.basic_lighting_diffuse/2.1.light_cube.vs"),
        SHADER("2.lighting/2.1.basic_lighting_diffuse/2.1.light_cube.fs"));
    if (!lightingProgram || !lightCubeProgram) {
        std::fprintf(stderr, "Failed to create shader program\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 5. Mesh: 同一份几何数据, 两种属性布局 ----
    // litCube   读位置 + 法线(光照要用);
    // lightCube 只读位置(灯泡不需要法线, 白色片元不看光照)。
    const t::Mesh litCube{vertices, sizeof(vertices), {
        {0, 3, 6 * sizeof(float), 0},                  // aPos:    3 float, 偏移 0
        {1, 3, 6 * sizeof(float), 3 * sizeof(float)},  // aNormal: 3 float, 偏移 3 float
    }};
    const t::Mesh lightCube{vertices, sizeof(vertices), {
        {0, 3, 6 * sizeof(float), 0},                  // aPos:    3 float, 偏移 0(法线被跳过)
    }};

    // ---- 6. 深度测试 ----
    glEnable(GL_DEPTH_TEST);

    // ---- 7. 光照参数(本课主角)----
    const glm::vec3 lightPos(1.2f, 1.0f, 2.0f);            // 灯泡位置(世界坐标)
    const glm::vec3 lightColor(1.0f, 1.0f, 1.0f);          // 白光
    const glm::vec3 objectColor(1.0f, 0.5f, 0.31f);        // 被照物体: 珊瑚橙

    // ---- 8. 鼠标输入接线(承 7.3)----
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSetScrollCallback(window, scrollCallback);

    // ---- 9. 渲染循环 ----
    while (!glfwWindowShouldClose(window)) {
        const float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);   // 比之前更暗的背景, 衬出光照
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // projection 用 fov(滚轮缩放); view 由键盘 + 鼠标实时算出
        int fbWidth = 0, fbHeight = 0;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        glm::mat4 projection = glm::perspective(
            glm::radians(fov),
            fbHeight ? (float)fbWidth / (float)fbHeight : 1.0f,
            0.1f, 100.0f);
        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);

        // ---- 9.1 被照亮的立方体 ----
        lightingProgram.setVec3("objectColor", objectColor);
        lightingProgram.setVec3("lightColor", lightColor);
        lightingProgram.setVec3("lightPos", lightPos);
        lightingProgram.setMat4("projection", projection);
        lightingProgram.setMat4("view", view);
        lightingProgram.setMat4("model", glm::mat4(1.0f));  // 立方体原地不动
        lightingProgram.setVec3("viewPos", cameraPos);


        litCube.draw();   // glDrawArrays(GL_TRIANGLES, 0, 36)

        // ---- 9.2 灯泡立方体(缩小的白色方块, 摆在 lightPos)----
        lightCubeProgram.setMat4("projection", projection);
        lightCubeProgram.setMat4("view", view);
        glm::mat4 lightModel = glm::mat4(1.0f);
        lightModel = glm::translate(lightModel, lightPos);
        lightModel = glm::scale(lightModel, glm::vec3(0.2f));   // 灯泡缩小 5 倍
        lightCubeProgram.setMat4("model", lightModel);

        lightCube.draw();

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // ---- 10. 清理: RAII 全自动 ----
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
