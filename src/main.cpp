// LearnOpenGL 2.lighting/5.2.light_casters_point: 点光(point light)
//
// 5.x 把"光源"抽象成三种形状, 5.2 是第二种: 点光。
//   点光 = 有位置、向四面八方辐射的光源, 距离越远越暗(衰减 attenuation)。
//   典型例子: 灯泡、蜡烛。衰减公式:
//       attenuation = 1 / (constant + linear·d + quadratic·d²)
//   constant/linear/quadratic 三系数来自 LearnOpenGL 的衰减速查表。
//
// 与 5.1(平行光)的区别:
//   * Light 里 direction 换回 position;
//   * lightDir = normalize(light.position - FragPos) —— 方向计算用回 FragPos;
//   * 多了 constant/linear/quadratic 三个衰减系数;
//   * 灯泡立方体回来了 —— 点光有位置可摆, 平行光没有。
//
// 关键点:
//   * Material 仍是贴图版(container2 + container2_specular) → TexturedMaterial;
//   * 光源用 include/gl_lighting.hpp 里的 PointLight struct;
//   * setLight 用带 prefix 的版本: setLight(program, "light", light)。
#include <glad/glad.h>       // 必须在 GLFW 之前
#include <GLFW/glfw3.h>

#include "gl_lighting.hpp"   // PointLight / TexturedMaterial + setMaterial / setLight
#include "gl_mesh.hpp"       // Mesh(VAO+VBO+EBO 组合所有权)
#include "gl_program.hpp"    // Program / Shader(GLObject CRTP 派生)
#include "gl_texture.hpp"

#include <glm/glm.hpp>                      // 核心: vec/mat 类型
#include <glm/gtc/matrix_transform.hpp>     // translate / scale / perspective / lookAt

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
#include "gl_cube.hpp"

namespace t = tutorial::gl;   // 命名空间别名(仅本文件作用域)

// CMake 已把 shader/ 复制到 exe 同级目录
#define SHADER(rel)   SHADER_DIR "/" rel
#define TEXTURE(rel)  TEXTURE_DIR "/" rel

// 立方体: 36 顶点, 每顶点 8 float(位置 vec3 + 法线 vec3 + UV vec2), 见 gl_cube.hpp。

// ============================================================================
// 场景: 贴图立方体(同一套贴图材质, 位置和朝向各不同)
// ============================================================================
struct TexturedCube {
    t::TexturedMaterial material;
    glm::vec3 position;
    glm::vec3 rotation;   // 欧拉角(度), 绕 X/Y/Z 轴
};

// 随机生成一整片贴图立方体: 位置与旋转都随机。
// 点光绕圈经过时, 每个立方体到光源的距离不同 → 衰减(近亮远暗)一目了然;
// 旋转随机 → 各面法线指向随机方向, 受光面/背光面也随机。
// 用 std::random_device 播种 → 每次运行布局都不同; 想要可复现就把
// gen 的种子换成固定值(如 std::mt19937 gen(42);)。
std::vector<TexturedCube> makeRandomCubes()
{
    std::vector<TexturedCube> cubes;

    std::random_device rd;                         // 真随机种子(每次运行不同)
    std::mt19937 gen(rd());
    std::uniform_real_distribution<float> posDist(-5.0f, 5.0f);    // XZ 平面散布范围
    std::uniform_real_distribution<float> rotDist( 0.0f, 360.0f);  // 每轴旋转 0..360°

    constexpr int kCubeCount = 40;

    for (int i = 0; i < kCubeCount; ++i) {
        TexturedCube c;
        c.material = {0, 1, 64.0f};                              // 同一套贴图材质
        c.position = glm::vec3(posDist(gen), 0.0f, posDist(gen));
        c.rotation = glm::vec3(rotDist(gen), rotDist(gen), rotDist(gen));
        cubes.push_back(c);
    }
    return cubes;
}

std::vector<TexturedCube> texturedCubes = makeRandomCubes();


// ============================================================================
// 光源: 点光(位置 + 衰减三系数 + 三色), 数字键 1-4 切换颜色
// ============================================================================
t::PointLight light;   // 默认位置 (1.2, 1.0, 2.0), 衰减 1.0 / 0.09 / 0.032

const glm::vec3 kLightPresets[] = {
    glm::vec3(1.0f, 1.0f, 1.0f),   // 1: 白
    glm::vec3(1.0f, 0.2f, 0.2f),   // 2: 红
    glm::vec3(0.2f, 1.0f, 0.2f),   // 3: 绿
    glm::vec3(0.2f, 0.4f, 1.0f),   // 4: 蓝
};

// ============================================================================
// 摄像机状态(FPS 自由镜头, 承 7.3)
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

    const float cameraSpeed = 2.5f * deltaTime;
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        cameraPos += cameraSpeed * cameraFront;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        cameraPos -= cameraSpeed * cameraFront;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        cameraPos -= glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        cameraPos += glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;

    // 数字键 1-4 切换灯光颜色(幂等, 无需去抖)
    if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS) light.setColor(kLightPresets[0]);
    if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS) light.setColor(kLightPresets[1]);
    if (glfwGetKey(window, GLFW_KEY_3) == GLFW_PRESS) light.setColor(kLightPresets[2]);
    if (glfwGetKey(window, GLFW_KEY_4) == GLFW_PRESS) light.setColor(kLightPresets[3]);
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
    float yoffset = lastY - ypos;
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

    GLFWwindow* window = glfwCreateWindow(800, 600, "5.2.light_casters_point", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "Failed to create GLFW window\n");
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);

    // ---- 1.5 鼠标输入接线 ----
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSetScrollCallback(window, scrollCallback);

    // ---- 2. glad ----
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to initialize GLAD\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 3+4. 两个着色器程序(物体光照 + 灯泡) ----
    const auto lightingProgram = t::Program::fromFiles(
        SHADER("2.lighting/5.2.light_casters_point/5.2.light_casters.vs"),
        SHADER("2.lighting/5.2.light_casters_point/5.2.light_casters.fs"));
    const auto lightCubeProgram = t::Program::fromFiles(
        SHADER("2.lighting/5.2.light_casters_point/5.2.light_cube.vs"),
        SHADER("2.lighting/5.2.light_casters_point/5.2.light_cube.fs"));
    if (!lightingProgram || !lightCubeProgram) {
        std::fprintf(stderr, "Failed to create shader program\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 5. Mesh: 同一份几何, 两种属性布局 ----
    // 被照亮的立方体: 位置 + 法线 + UV(8 float/顶点)
    const t::Mesh litCube{t::cubeVertices, sizeof(t::cubeVertices), {
        {0, 3, 8 * sizeof(float), 0},
        {1, 3, 8 * sizeof(float), 3 * sizeof(float)},
        {2, 2, 8 * sizeof(float), 6 * sizeof(float)},
    }};
    // 灯泡立方体: 只要位置(3 float/顶点), 用同一份数据 + 同一个 stride
    const t::Mesh lightCube{t::cubeVertices, sizeof(t::cubeVertices), {
        {0, 3, 8 * sizeof(float), 0},
    }};

    const auto container2     = t::Texture2D::fromFile(TEXTURE("2.lighting/container2.png"));
    const auto container2spec = t::Texture2D::fromFile(TEXTURE("2.lighting/container2_specular.png"));
    if (!container2 || !container2spec) {
        std::fprintf(stderr, "Failed to load textures\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    container2.bind(0);
    container2spec.bind(1);

    // ---- 6. 深度测试 ----
    glEnable(GL_DEPTH_TEST);

    // ---- 7. 光源: 文件作用域全局 PointLight(见"光源"区) ----
    // 数字键 1-4 在 processInput 里用 light.setColor() 切换颜色。

    // ---- 8. 渲染循环 ----
    while (!glfwWindowShouldClose(window)) {
        const float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        int fbWidth = 0, fbHeight = 0;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        glm::mat4 projection = glm::perspective(
            glm::radians(fov),
            fbHeight ? (float)fbWidth / (float)fbHeight : 1.0f,
            0.1f, 100.0f);
        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);

        // ---- 8.0 点光位置绕圈运动: 观察"近亮远暗"的距离衰减 ----
        const float t = static_cast<float>(glfwGetTime());
        light.position = glm::vec3(
            std::sin(glm::radians(t * 45.0f)) * 2.0f,
            1.0f + std::sin(glm::radians(t * 30.0f)) * 0.5f,
            std::cos(glm::radians(t * 45.0f)) * 2.0f);

        // ---- 8.1 画被照亮的立方体 ----
        t::setLight(lightingProgram, "light", light);    // 带 prefix 的新版 setter
        lightingProgram.setVec3("viewPos", cameraPos);   // 镜面高光用的视线起点
        lightingProgram.setMat4("projection", projection);
        lightingProgram.setMat4("view", view);

        for (const TexturedCube& c : texturedCubes) {
            t::setMaterial(lightingProgram, c.material);
            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, c.position);            // 摆到各自位置
            model = glm::rotate(model, glm::radians(c.rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
            model = glm::rotate(model, glm::radians(c.rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
            model = glm::rotate(model, glm::radians(c.rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
            lightingProgram.setMat4("model", model);
            litCube.draw();                                       // 同一个 Mesh, 不同 model
        }

        // ---- 8.2 灯泡立方体: 摆到点光位置, 纯白色(5.2 light_cube.fs 固定输出白色) ----
        lightCubeProgram.setMat4("projection", projection);
        lightCubeProgram.setMat4("view", view);
        glm::mat4 lightModel = glm::mat4(1.0f);
        lightModel = glm::translate(lightModel, light.position);
        lightModel = glm::scale(lightModel, glm::vec3(0.2f));
        lightCubeProgram.setMat4("model", lightModel);
        lightCube.draw();

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // ---- 9. 清理: RAII 全自动 ----
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
