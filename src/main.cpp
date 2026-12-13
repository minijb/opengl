// 随摄像机移动的聚光灯。绕圈的白色立方体沿用点光源的位置。
#include <glad/glad.h>       // 必须在 GLFW 之前
#include <GLFW/glfw3.h>

#include "gl_camera.hpp"     // Camera(FPS 相机类, RAII)
#include "gl_lighting.hpp"   // PointLight / TexturedMaterial + setMaterial / setLight
#include "gl_mesh.hpp"       // Mesh(VAO+VBO+EBO 组合所有权)
#include "gl_program.hpp"    // Program / Shader(GLObject CRTP 派生)
#include "gl_texture.hpp"
#include "gl_transform.hpp"
#include "window.hpp"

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

// 同一套材质和几何, 每个立方体只保存自己的变换。
std::vector<t::Transform> makeRandomCubes()
{
    std::vector<t::Transform> cubes;

    std::random_device rd;                         // 真随机种子(每次运行不同)
    std::mt19937 gen(rd());
    std::uniform_real_distribution<float> posDist(-5.0f, 5.0f);    // XZ 平面散布范围
    std::uniform_real_distribution<float> rotDist( 0.0f, 360.0f);  // 每轴旋转 0..360°

    constexpr int kCubeCount = 40;
    cubes.reserve(kCubeCount);

    for (int i = 0; i < kCubeCount; ++i) {
        t::Transform c;
        c.position = glm::vec3(posDist(gen), 0.0f, posDist(gen));
        c.rotationDegrees = glm::vec3(rotDist(gen), rotDist(gen), rotDist(gen));
        cubes.push_back(c);
    }
    return cubes;
}

// ============================================================================
// 光源: 点光(位置 + 衰减三系数 + 三色), 数字键 1-4 切换颜色
// ============================================================================
t::PointLight light;   // 默认位置 (1.2, 1.0, 2.0), 衰减 1.0 / 0.09 / 0.032
t::SpotLight spotlight;

const glm::vec3 kLightPresets[] = {
    glm::vec3(1.0f, 1.0f, 1.0f),   // 1: 白
    glm::vec3(1.0f, 0.2f, 0.2f),   // 2: 红
    glm::vec3(0.2f, 1.0f, 0.2f),   // 3: 绿
    glm::vec3(0.2f, 0.4f, 1.0f),   // 4: 蓝
};

// ============================================================================
// 摄像机:RAII 相机类(见 include/gl_camera.hpp), 承 7.4。
// 原先散落的 cameraPos/Front/Up/yaw/pitch/fov 全部收进这个对象,
// 构造即完整可用。起始位置沿用原 cameraPos = (0, 0, 3)。
// ============================================================================
t::Camera camera{glm::vec3(0.0f, 0.0f, 3.0f)};

bool  firstMouse = true;                 // 鼠标回调跨帧记忆, 留在类外
float lastX = 400.0f, lastY = 300.0f;

float deltaTime = 0.0f;
float lastFrame = 0.0f;

void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        camera.processKeyboard(t::CameraMovement::Forward, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        camera.processKeyboard(t::CameraMovement::Backward, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        camera.processKeyboard(t::CameraMovement::Left, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        camera.processKeyboard(t::CameraMovement::Right, deltaTime);

    // 数字键仅更新点光源数据, 当前绘制使用聚光灯。
    if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS) light.color.setColor(kLightPresets[0]);
    if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS) light.color.setColor(kLightPresets[1]);
    if (glfwGetKey(window, GLFW_KEY_3) == GLFW_PRESS) light.color.setColor(kLightPresets[2]);
    if (glfwGetKey(window, GLFW_KEY_4) == GLFW_PRESS) light.color.setColor(kLightPresets[3]);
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

    // 灵敏度缩放 + pitch 钳制 + 基向量重算, 都交给相机类内部处理
    camera.processMouseMovement(xoffset, yoffset);
}

void scrollCallback(GLFWwindow* /*window*/, double /*xoffset*/, double yoffset)
{
    camera.processMouseScroll(static_cast<float>(yoffset));
}

int main()
{
    // 逆序析构保证 GL 资源先释放, 再销毁窗口和 GLFW。提前返回也遵守此顺序。
    tutorial::GlfwContext context;
    if (!context) return -1;
    tutorial::Window window{"Spotlight", 800, 600};
    if (!window) return -1;

    // ---- 1.5 鼠标输入接线 ----
    glfwSetInputMode(window.get(), GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    glfwSetCursorPosCallback(window.get(), mouseCallback);
    glfwSetScrollCallback(window.get(), scrollCallback);

    // ---- 3+4. 两个着色器程序(物体光照 + 灯泡) ----
    const auto lightingProgram = t::Program::fromFiles(
        SHADER("0.test_min/1.cast_spot_light.vs"),
        SHADER("0.test_min/1.cast_spot_light.fs"));
    const auto lightCubeProgram = t::Program::fromFiles(
        SHADER("2.lighting/5.2.light_casters_point/5.2.light_cube.vs"),
        SHADER("2.lighting/5.2.light_casters_point/5.2.light_cube.fs"));
    if (!lightingProgram || !lightCubeProgram) {
        std::fprintf(stderr, "Failed to create shader program\n");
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
        return -1;
    }

    const auto cubes = makeRandomCubes();
    const t::TexturedMaterial material{0, 1, 64.0f};
    container2.bind(material.diffuseUnit);
    container2spec.bind(material.specularUnit);
    lightingProgram.use();
    t::setMaterial(lightingProgram, material);  // uniform 保留在程序中, 只需设置一次

    glEnable(GL_DEPTH_TEST);
    lastFrame = static_cast<float>(glfwGetTime());

    // ---- 8. 渲染循环 ----
    while (!window.shouldClose()) {
        const float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window.get());

        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        const auto [fbWidth, fbHeight] = window.framebufferSize();
        glm::mat4 projection = glm::perspective(
            glm::radians(camera.fov()),
            fbHeight ? (float)fbWidth / (float)fbHeight : 1.0f,
            0.1f, 100.0f);
        glm::mat4 view = camera.viewMatrix();

        // ---- 8.0 灯泡标记绕圈运动 ----
        const float t = static_cast<float>(glfwGetTime());
        light.position = glm::vec3(
            std::sin(glm::radians(t * 45.0f)) * 2.0f,
            1.0f + std::sin(glm::radians(t * 30.0f)) * 0.5f,
            std::cos(glm::radians(t * 45.0f)) * 2.0f);

        spotlight.position = camera.position();
        spotlight.direction = camera.front();

        // ---- 8.1 画被照亮的立方体 ----
        lightingProgram.use();
        t::setLight(lightingProgram, "light", spotlight);    // 带 prefix 的新版 setter
        lightingProgram.setVec3("viewPos", camera.position());   // 镜面高光用的视线起点
        lightingProgram.setMat4("projection", projection);
        lightingProgram.setMat4("view", view);

        for (const auto& cube : cubes) {
            lightingProgram.setMat4("model", cube.modelMatrix());
            litCube.draw();
        }

        // ---- 8.2 灯泡立方体: 摆到点光位置, 纯白色(5.2 light_cube.fs 固定输出白色) ----
        lightCubeProgram.use();
        lightCubeProgram.setMat4("projection", projection);
        lightCubeProgram.setMat4("view", view);
        t::Transform lamp;
        lamp.position = light.position;
        lamp.scale = glm::vec3(0.2f);
        lightCubeProgram.setMat4("model", lamp.modelMatrix());
        lightCube.draw();

        window.swapBuffers();
        window.pollEvents();
    }

    return 0;
}
