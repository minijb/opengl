// 第一盏聚光灯跟随摄像机，彩色立方体标记各个点光源的位置。
#include <glad/glad.h>       // 必须在 GLFW 之前
#include <GLFW/glfw3.h>

#include "gl_cube.hpp"
#include "gl_camera.hpp"     // Camera(FPS 相机类, RAII)
#include "gl_lighting.hpp"   // SceneLights / TexturedMaterial + setMaterial / setLightArray
#include "gl_mesh.hpp"       // Mesh(VAO+VBO+EBO 组合所有权)
#include "gl_program.hpp"    // Program / Shader(GLObject CRTP 派生)
#include "gl_texture.hpp"
#include "gl_transform.hpp"
#include "window.hpp"

#include <glm/glm.hpp>                      // 核心: vec/mat 类型
#include <glm/gtc/matrix_transform.hpp>     // translate / scale / perspective / lookAt

#include <cstdio>
#include <vector>

namespace t = tutorial::gl;   // 命名空间别名(仅本文件作用域)

// CMake 已把 shader/ 复制到 exe 同级目录
#define SHADER(rel)   SHADER_DIR "/" rel
#define TEXTURE(rel)  TEXTURE_DIR "/" rel

// 数组容量与 1.cast_spot_light.fs 中的 MAX_*_LIGHTS 对应。
constexpr std::size_t kMaxDirLights = 1;
constexpr std::size_t kMaxPointLights = 20;
constexpr std::size_t kMaxSpotLights = 2;

// 数字键 1-4 切换第一盏点光源的颜色。
constexpr float kPointDiffuse = 3.75f;
const glm::vec3 kLightPresets[] = {
    glm::vec3(1.0f, 1.0f, 1.0f),   // 1: 白
    glm::vec3(1.0f, 0.09f, 0.04f), // 2: 红
    glm::vec3(0.2f, 1.0f, 0.2f),   // 3: 绿
    glm::vec3(0.2f, 0.4f, 1.0f),   // 4: 蓝
};

// 每组由一盏点光源和三个箱子组成。按前、中、后排列。
struct LightGroup {
    float x;
    float z;
    glm::vec3 color;
};

const LightGroup kGroups[] = {
    {-3.0f,  3.0f, kLightPresets[1]},
    { 3.0f,  3.0f, {0.05f, 0.38f, 1.0f}},
    {-3.8f,  0.0f, {1.0f, 0.45f, 0.04f}},
    { 3.8f,  0.0f, {0.04f, 0.83f, 0.53f}},
    {-4.6f, -3.0f, {1.0f, 0.08f, 0.48f}},
    { 4.6f, -3.0f, {0.48f, 0.12f, 1.0f}},
};

void setPointColor(t::PointLight& point, const glm::vec3& color)
{
    point.color.diffuse = color * kPointDiffuse;
    point.color.specular = point.color.diffuse * 0.5f;
}

void setupScene(std::vector<t::Transform>& cubes, t::SceneLights& scene)
{
    auto addStack = [&cubes](float x, float z, int height) {
        for (int level = 0; level < height; ++level) {
            t::Transform cube;
            cube.position = glm::vec3(x, level + 0.5f, z);
            cubes.push_back(cube);
        }
    };

    // 两侧各 9 个箱子，外侧叠高，灯放在内侧偏前的位置。
    for (const auto& group : kGroups) {
        const float outward = group.x < 0.0f ? -1.0f : 1.0f;
        addStack(group.x, group.z, 1);
        addStack(group.x + outward, group.z, 2);

        auto& point = scene.points.emplace_back();
        point.position = glm::vec3(group.x - outward * 1.18f, 0.92f, group.z + 1.25f);
        setPointColor(point, group.color);
        point.attenuation = {1.0f, 0.28f, 0.82f};
    }

    // 中央 3 个箱子接收手电筒光，后墙 19 个箱子接收固定聚光。
    for (int x = -1; x <= 1; ++x)
        addStack(static_cast<float>(x), 0.0f, 1);
    for (int x = -4; x <= 4; ++x)
        addStack(static_cast<float>(x), -5.5f, x == 0 ? 3 : 2);

    auto& sun = scene.directional.emplace_back();
    sun.direction = glm::vec3(-0.22f, -1.0f, -0.75f);
    sun.color.diffuse = glm::vec3(0.38f);
    sun.color.specular = glm::vec3(0.12f);

    scene.spots.resize(2);
    auto& flashlight = scene.spots[0];
    flashlight.setConeDegrees(4.0f, 7.5f);
    flashlight.attenuation = {1.0f, 0.015f, 0.003f};
    flashlight.color.diffuse = glm::vec3(1.9f);
    flashlight.color.specular = glm::vec3(0.8f);

    auto& wallLight = scene.spots[1];
    wallLight.position = glm::vec3(0.0f, 3.6f, -1.0f);
    wallLight.direction = glm::vec3(0.0f, 1.3f, -5.0f) - wallLight.position;
    wallLight.setConeDegrees(11.0f, 19.0f);
    wallLight.color.diffuse = glm::vec3(3.2f, 2.4f, 1.25f);
    wallLight.color.specular = glm::vec3(0.5f);
}

// 从前上方俯视中央箱子，初始视野覆盖两侧的点光源。
t::Camera camera{{0.0f, 7.8f, 11.45f}, {0.0f, 1.0f, 0.0f}, -90.0f, -31.1f};

bool  firstMouse = true;                 // 鼠标回调跨帧记忆, 留在类外
float lastX = 400.0f, lastY = 300.0f;

float deltaTime = 0.0f;
float lastFrame = 0.0f;

void processInput(GLFWwindow* window, t::SceneLights& scene)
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

    if (scene.points.empty()) return;
    for (int key = GLFW_KEY_1; key <= GLFW_KEY_4; ++key) {
        if (glfwGetKey(window, key) == GLFW_PRESS)
            setPointColor(scene.points[0], kLightPresets[key - GLFW_KEY_1]);
    }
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
    tutorial::Window window{"Multiple Lights", 800, 600};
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
        SHADER("2.lighting/3.2.materials_exercise1/3.2.light_cube.vs"),
        SHADER("2.lighting/3.2.materials_exercise1/3.2.light_cube.fs"));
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
    t::Transform lamp;
    lamp.scale = glm::vec3(0.16f);

    const auto container2     = t::Texture2D::fromFile(TEXTURE("2.lighting/container2.png"));
    const auto container2spec = t::Texture2D::fromFile(TEXTURE("2.lighting/container2_specular.png"));
    if (!container2 || !container2spec) {
        std::fprintf(stderr, "Failed to load textures\n");
        return -1;
    }

    std::vector<t::Transform> cubes;
    t::SceneLights scene;
    setupScene(cubes, scene);

    // 用压扁的立方体做中性灰地面，便于观察光斑和距离衰减。
    t::Transform floor;
    floor.position = glm::vec3(0.0f, -0.1f, -0.5f);
    floor.scale = glm::vec3(14.0f, 0.2f, 13.0f);
    const unsigned char gray[] = {94, 94, 94, 255};
    const unsigned char black[] = {0, 0, 0, 255};
    const t::Texture2D floorDiffuse{gray, 1, 1, GL_RGBA};
    const t::Texture2D floorSpecular{black, 1, 1, GL_RGBA};

    const t::TexturedMaterial material{0, 1, 64.0f};
    lightingProgram.use();
    t::setMaterial(lightingProgram, material);  // uniform 保留在程序中, 只需设置一次
    lightingProgram.setVec3("globalAmbient", glm::vec3(0.1f));

    glEnable(GL_DEPTH_TEST);
    lastFrame = static_cast<float>(glfwGetTime());

    // ---- 8. 渲染循环 ----
    while (!window.shouldClose()) {
        const float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window.get(), scene);

        glClearColor(0.035f, 0.045f, 0.07f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        const auto [fbWidth, fbHeight] = window.framebufferSize();
        glm::mat4 projection = glm::perspective(
            glm::radians(camera.fov()),
            fbHeight ? (float)fbWidth / (float)fbHeight : 1.0f,
            0.1f, 100.0f);
        glm::mat4 view = camera.viewMatrix();

        // ---- 8.0 手电筒跟随摄像机 ----
        if (!scene.spots.empty()) {
            scene.spots[0].position = camera.position();
            scene.spots[0].direction = camera.front();
        }

        // ---- 8.1 画被照亮的立方体 ----
        lightingProgram.use();
        lightingProgram.setVec3("viewPos", camera.position());   // 镜面高光用的视线起点
        lightingProgram.setMat4("projection", projection);
        lightingProgram.setMat4("view", view);
        // 所有箱子共享同一组光源，每帧在绘制前上传一次。
        t::setLightArray(lightingProgram, "dirLights", "dirLightCount", scene.directional, kMaxDirLights);
        const auto pointCount = t::setLightArray(
            lightingProgram, "pointLights", "pointLightCount", scene.points, kMaxPointLights);
        t::setLightArray(lightingProgram, "spotLights", "spotLightCount", scene.spots, kMaxSpotLights);

        floorDiffuse.bind(material.diffuseUnit);
        floorSpecular.bind(material.specularUnit);
        lightingProgram.setMat4("model", floor.modelMatrix());
        litCube.draw();

        container2.bind(material.diffuseUnit);
        container2spec.bind(material.specularUnit);
        for (const auto& cube : cubes) {
            lightingProgram.setMat4("model", cube.modelMatrix());
            litCube.draw();
        }

        // ---- 8.2 复用同一个灯泡模型，逐个标记点光源的位置 ----
        lightCubeProgram.use();
        lightCubeProgram.setMat4("projection", projection);
        lightCubeProgram.setMat4("view", view);
        for (std::size_t i = 0; i < pointCount; ++i) {
            lamp.position = scene.points[i].position;
            lightCubeProgram.setVec3("lightColor", scene.points[i].color.diffuse / kPointDiffuse);
            lightCubeProgram.setMat4("model", lamp.modelMatrix());
            lightCube.draw();
        }

        window.swapBuffers();
        window.pollEvents();
    }

    return 0;
}
