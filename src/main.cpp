// LearnOpenGL 2.lighting/3.x materials 扩展: 多材质 + 多立方体 + 灯光切色
//
// 承 3.2(材质/光源 struct 化), 本课把"一个材质一个立方体"扩展成"多种材质各占一个
// 立方体": 每个 LitCube = 一个 Material + 一个世界位置, 循环里逐个套 model + 材质。
//
// 材质值取自经典"材质表"(祖母绿/翡翠/金/银/铜/红宝石/绿松石/塑料),
// 每个材质的 ambient/diffuse/specular/shininess 都不同, 可直接对比颜色与高光锐度。
//
// 关键点:
//   * 灯光切色: Light::setColor(基础色) 派生 ambient/diffuse/specular, 数字键 1-4 切换;
//   * 同一份立方体 Mesh 复用, 每帧循环里只换 model(位置)与 material(材质);
//   * shininess 越大镜面光斑越小越锐利(对比翡翠 12.8 vs 红宝石 76.8)。
//
// 注意: vs 里的 Normal = mat3(transpose(inverse(model))) * aNormal 是法线矩阵;
// 本课只有平移(无缩放/旋转), 它等于没变, 先记住这个公式即可。
#include <glad/glad.h>       // 必须在 GLFW 之前
#include <GLFW/glfw3.h>

#include "gl_lighting.hpp"   // Material / Light struct + setMaterial / setLight
#include "gl_mesh.hpp"       // Mesh(VAO+VBO+EBO 组合所有权)
#include "gl_program.hpp"    // Program / Shader(GLObject CRTP 派生)

#include <glm/glm.hpp>                      // 核心: vec/mat 类型
#include <glm/gtc/matrix_transform.hpp>     // translate / scale / perspective / lookAt

#include <cmath>
#include <cstdio>

namespace t = tutorial::gl;   // 命名空间别名(仅本文件作用域)

// CMake 已把 shader/ 复制到 exe 同级目录
#define SHADER(rel)   SHADER_DIR "/" rel

// 立方体: 36 个顶点(6 面 × 每面 2 个三角形), 每顶点 6 个 float(位置 vec3 + 法线 vec3)。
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
// 场景: 多个"材质 + 位置"的立方体(每个材质一个 cube)
// ============================================================================
struct LitCube {
    t::Material material;
    glm::vec3   position;
};

// 8 种真实世界材质(经典材质表), 摆成 2 行 × 4 列的格子。
// Material{ambient, diffuse, specular, shininess} —— shininess 已 × 128(表的原值 × 128)。
LitCube cubes[] = {
    // 祖母绿 emerald: 暗绿, 高光强
    { t::Material{glm::vec3(0.0215f, 0.1745f, 0.0215f),
                  glm::vec3(0.07568f, 0.61424f, 0.07568f),
                  glm::vec3(0.633f, 0.727811f, 0.633f), 76.8f},
      glm::vec3(-1.5f, 1.0f, 0.0f) },
    // 翡翠 jade: 亮绿, 高光弱
    { t::Material{glm::vec3(0.135f, 0.2225f, 0.1575f),
                  glm::vec3(0.54f, 0.89f, 0.63f),
                  glm::vec3(0.316228f, 0.316228f, 0.316228f), 12.8f},
      glm::vec3(-0.5f, 1.0f, 0.0f) },
    // 金 gold
    { t::Material{glm::vec3(0.24725f, 0.1995f, 0.0745f),
                  glm::vec3(0.75164f, 0.60648f, 0.22648f),
                  glm::vec3(0.628281f, 0.555802f, 0.366065f), 51.2f},
      glm::vec3(0.5f, 1.0f, 0.0f) },
    // 银 silver
    { t::Material{glm::vec3(0.19225f, 0.19225f, 0.19225f),
                  glm::vec3(0.50754f, 0.50754f, 0.50754f),
                  glm::vec3(0.508273f, 0.508273f, 0.508273f), 51.2f},
      glm::vec3(1.5f, 1.0f, 0.0f) },
    // 铜 copper
    { t::Material{glm::vec3(0.19125f, 0.0735f, 0.0225f),
                  glm::vec3(0.7038f, 0.27048f, 0.0828f),
                  glm::vec3(0.256777f, 0.137622f, 0.086014f), 12.8f},
      glm::vec3(-1.5f, -1.0f, 0.0f) },
    // 红宝石 ruby
    { t::Material{glm::vec3(0.1745f, 0.01175f, 0.01175f),
                  glm::vec3(0.61424f, 0.04136f, 0.04136f),
                  glm::vec3(0.727811f, 0.626959f, 0.626959f), 76.8f},
      glm::vec3(-0.5f, -1.0f, 0.0f) },
    // 绿松石 turquoise
    { t::Material{glm::vec3(0.1f, 0.18725f, 0.1745f),
                  glm::vec3(0.396f, 0.74151f, 0.69102f),
                  glm::vec3(0.297254f, 0.30829f, 0.306678f), 12.8f},
      glm::vec3(0.5f, -1.0f, 0.0f) },
    // 青色塑料 cyan plastic
    { t::Material{glm::vec3(0.0f, 0.1f, 0.06f),
                  glm::vec3(0.0f, 0.50980392f, 0.50980392f),
                  glm::vec3(0.50196078f, 0.50196078f, 0.50196078f), 32.0f},
      glm::vec3(1.5f, -1.0f, 0.0f) },
};

// ============================================================================
// 光源 + 灯光颜色预设(数字键 1-4 切换)
// ============================================================================
t::Light light;   // 默认 = 白光(0.2 / 0.5 / 1.0), 与 setColor(白色) 一致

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

    GLFWwindow* window = glfwCreateWindow(800, 600, "materials_multiple", nullptr, nullptr);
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

    // ---- 3+4. 两个着色器程序 ----
    const auto lightingProgram = t::Program::fromFiles(
        SHADER("2.lighting/3.2.materials_exercise1/3.2.materials.vs"),
        SHADER("2.lighting/3.2.materials_exercise1/3.2.materials.fs"));
    const auto lightCubeProgram = t::Program::fromFiles(
        SHADER("2.lighting/3.2.materials_exercise1/3.2.light_cube.vs"),
        SHADER("2.lighting/3.2.materials_exercise1/3.2.light_cube.fs"));
    if (!lightingProgram || !lightCubeProgram) {
        std::fprintf(stderr, "Failed to create shader program\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 5. Mesh: 同一份几何, 两种属性布局 ----
    const t::Mesh litCube{vertices, sizeof(vertices), {
        {0, 3, 6 * sizeof(float), 0},
        {1, 3, 6 * sizeof(float), 3 * sizeof(float)},
    }};
    const t::Mesh lightCube{vertices, sizeof(vertices), {
        {0, 3, 6 * sizeof(float), 0},
    }};

    // ---- 6. 深度测试 ----
    glEnable(GL_DEPTH_TEST);

    // ---- 7. 光源: 已是文件作用域全局(见"光源 + 灯光颜色预设"区)----
    // 默认白光; 数字键 1-4 在 processInput 里用 light.setColor() 切换颜色。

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

        // ---- 8.1 逐材质画被照亮的立方体 ----
        t::setLight(lightingProgram, light);             // light.* 各立方体共用
        lightingProgram.setVec3("viewPos", cameraPos);   // 镜面高光用的视线起点
        lightingProgram.setMat4("projection", projection);
        lightingProgram.setMat4("view", view);

        for (const LitCube& c : cubes) {
            t::setMaterial(lightingProgram, c.material);  // 每个立方体自己的材质
            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, c.position);    // 摆到各自位置
            lightingProgram.setMat4("model", model);
            litCube.draw();                               // 同一个 Mesh, 不同 model/material
        }

        // ---- 8.2 灯泡立方体(练习 1: 颜色跟随光源)----
        lightCubeProgram.setMat4("projection", projection);
        lightCubeProgram.setMat4("view", view);
        glm::mat4 lightModel = glm::mat4(1.0f);
        lightModel = glm::translate(lightModel, light.position);
        lightModel = glm::scale(lightModel, glm::vec3(0.2f));
        lightCubeProgram.setMat4("model", lightModel);
        lightCubeProgram.setVec3("lightColor", light.diffuse);   // ← 练习 1 的关键

        lightCube.draw();

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // ---- 9. 清理: RAII 全自动 ----
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
