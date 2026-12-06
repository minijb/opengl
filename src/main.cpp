// LearnOpenGL 2.lighting/4.2.lighting_maps_specular_map: 光照贴图(漫反射 + 镜面)
//
// 3.x 用 vec3 颜色当材质, 4.x 换成贴图: 每个片元的颜色不再是一个统一值,
// 而是从贴图逐片元采样。本课(4.2)用两张贴图:
//   diffuse map  = container2.png           → 物体"本色"(木箱 + 钢边)
//   specular map = container2_specular.png  → 哪些区域有镜面高光(钢边亮、木头暗)
//
// 关键点:
//   * Material 的 diffuse/specular 是 sampler2D → 用 TexturedMaterial(存纹理单元号);
//   * 立方体带 UV 属性(8 float/顶点), 见 include/gl_cube.hpp 的 cubeVertices;
//   * 灯泡仍用独立 light_cube shader(纯色, 不做光照)。
#include <glad/glad.h>       // 必须在 GLFW 之前
#include <GLFW/glfw3.h>

#include "gl_lighting.hpp"   // Material / Light struct + setMaterial / setLight
#include "gl_mesh.hpp"       // Mesh(VAO+VBO+EBO 组合所有权)
#include "gl_program.hpp"    // Program / Shader(GLObject CRTP 派生)
#include "gl_texture.hpp"

#include <glm/glm.hpp>                      // 核心: vec/mat 类型
#include <glm/gtc/matrix_transform.hpp>     // translate / scale / perspective / lookAt

#include <cmath>
#include <cstdio>
#include "gl_cube.hpp"

namespace t = tutorial::gl;   // 命名空间别名(仅本文件作用域)

// CMake 已把 shader/ 复制到 exe 同级目录
#define SHADER(rel)   SHADER_DIR "/" rel
#define TEXTURE(rel)  TEXTURE_DIR "/" rel

// 立方体: 36 个顶点(6 面 × 每面 2 个三角形), 每顶点 6 个 float(位置 vec3 + 法线 vec3)。

// ============================================================================
// 场景: 多个"材质 + 位置"的立方体(每个材质一个 cube)
// ============================================================================
struct LitCube {
    t::Material material;
    glm::vec3   position;
};

struct TexturedCube {
    t::TexturedMaterial material;
    glm::vec3 position;
};

// 两个贴图立方体: 同一套贴图材质(单元 0/1, shininess 64), 摆在不同位置
TexturedCube texturedCubes[] = {
    { {0, 1, 64.0f}, glm::vec3(-1.0f, 0.0f, 0.0f) },
    { {0, 1, 64.0f}, glm::vec3( 1.0f, 0.0f, 0.0f) },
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

    GLFWwindow* window = glfwCreateWindow(800, 600, "4.2.lighting_maps", nullptr, nullptr);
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
        SHADER("2.lighting/4.2.lighting_maps_specular_map/4.2.lighting_maps.vs"),
        SHADER("2.lighting/4.2.lighting_maps_specular_map/4.2.lighting_maps.fs"));
    const auto lightCubeProgram = t::Program::fromFiles(
        SHADER("2.lighting/4.2.lighting_maps_specular_map/4.2.light_cube.vs"),
        SHADER("2.lighting/4.2.lighting_maps_specular_map/4.2.light_cube.fs"));
    if (!lightingProgram || !lightCubeProgram) {
        std::fprintf(stderr, "Failed to create shader program\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ---- 5. Mesh: 同一份几何, 两种属性布局 ----
    const t::Mesh litCube{t::cubeVertices, sizeof(t::cubeVertices), {
        {0, 3, 8 * sizeof(float), 0},
        {1, 3, 8 * sizeof(float), 3 * sizeof(float)},
        {2, 2, 8 * sizeof(float), 6 * sizeof(float)},
    }};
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

        // for (const LitCube& c : cubes) {
        //     t::setMaterial(lightingProgram, c.material);  // 每个立方体自己的材质
        //     glm::mat4 model = glm::mat4(1.0f);
        //     model = glm::translate(model, c.position);    // 摆到各自位置
        //     lightingProgram.setMat4("model", model);
        //     litCube.draw();                               // 同一个 Mesh, 不同 model/material
        // }
        
        for (const TexturedCube& c : texturedCubes) {
            t::setMaterial(lightingProgram, c.material);
            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, c.position);
            lightingProgram.setMat4("model", model);
            litCube.draw();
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
