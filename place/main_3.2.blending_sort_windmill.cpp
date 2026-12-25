// LearnOpenGL 混合。空格切换实验，↑↓ 调整玻璃 Alpha。
#include "gl_camera.hpp"
#include "gl_cube.hpp"
#include "gl_lighting.hpp"
#include "gl_model_loader.hpp"
#include "gl_transform.hpp"
#include "snapshot.hpp"
#include "window.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <exception>
#include <string>
#include <string_view>
#include <vector>

namespace t = tutorial::gl;

namespace {
// 保留 windmill.obj 的原始尺寸，岛底在 y = -0.45，门前的石阶沿 +Z 通向湖面。
constexpr float waterLevel = -0.45f;
constexpr float nearPlane = 0.05f, farPlane = 150.0f;
const t::Camera startCamera{{4.45f, 3.02f, 8.9f}, {0, 1, 0}, -113.0f, -8.7f};
t::Camera camera = startCamera;
bool skyLight = true, lanterns = true, spotlight = true;
enum class Experiment { Cutout, Blend, Order, DepthWrite };
Experiment experiment = Experiment::Blend;
int alphaPercent = 50;

void updateTitle(GLFWwindow* window) {
    std::string title;
    switch (experiment) {
        case Experiment::Cutout: title = "F1   左：直接输出    右：discard 透明边角"; break;
        case Experiment::Blend: title = "F2   左：仅 discard    右：discard + Alpha 混合"; break;
        case Experiment::Order: title = "F3   左：从近到远    右：从远到近（均关闭深度写入）"; break;
        case Experiment::DepthWrite: title = "F4   左：写深度    右：不写深度（均从近到远）"; break;
    }
    title += "    α " + std::to_string(alphaPercent) + "%    ↑↓ 调节    空格 切换    WASD 移动    R 复位    Esc 退出";
    glfwSetWindowTitle(window, title.c_str());
}

void keyCallback(GLFWwindow* window, int key, int, int action, int) {
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_SPACE) experiment = static_cast<Experiment>((int(experiment) + 1) % 4);
    if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F4) experiment = static_cast<Experiment>(key - GLFW_KEY_F1);
    if (key == GLFW_KEY_UP) alphaPercent = std::min(100, alphaPercent + 10);
    if (key == GLFW_KEY_DOWN) alphaPercent = std::max(10, alphaPercent - 10);
    if (key == GLFW_KEY_1) skyLight = !skyLight;
    if (key == GLFW_KEY_2) lanterns = !lanterns;
    if (key == GLFW_KEY_3) spotlight = !spotlight;
    if (key == GLFW_KEY_R) camera = startCamera;
    updateTitle(window);
}

void mouseCallback(GLFWwindow*, double x, double y) {
    static double lastX = x, lastY = y;
    camera.processMouseMovement(float(x - lastX), float(lastY - y));
    lastX = x;
    lastY = y;
}

void moveCamera(const tutorial::Window& window, float dt) {
    if (window.keyPressed(GLFW_KEY_W)) camera.processKeyboard(t::CameraMovement::Forward, dt);
    if (window.keyPressed(GLFW_KEY_S)) camera.processKeyboard(t::CameraMovement::Backward, dt);
    if (window.keyPressed(GLFW_KEY_A)) camera.processKeyboard(t::CameraMovement::Left, dt);
    if (window.keyPressed(GLFW_KEY_D)) camera.processKeyboard(t::CameraMovement::Right, dt);
    // 湖面着色器只处理水面以上的视角。
    auto eye = camera.position();
    eye.y = std::max(eye.y, waterLevel + 0.15f);
    camera.setPosition(eye);
}

// 复用同一份立方体几何搭栈桥和灯座，灯罩中心也就是点光源的位置。
struct Island {
    t::SceneLights lights;
    std::vector<t::Transform> timber;

    void box(glm::vec3 center, glm::vec3 size) {
        timber.push_back({center, {}, size});
    }

    void lantern(glm::vec3 p, float base) {
        auto& lamp = lights.points.emplace_back();
        lamp.position = p;
        lamp.color.diffuse = {1.85f, 0.83f, 0.24f};
        lamp.color.specular = {0.62f, 0.32f, 0.12f};
        lamp.attenuation = {1.0f, 0.85f, 6.5f};

        const float height = p.y - 0.12f - base;
        box({p.x, base + 0.5f * height, p.z}, {0.09f, height, 0.09f});
        box(p - glm::vec3(0, 0.12f, 0), {0.22f, 0.04f, 0.22f});
        box(p + glm::vec3(0, 0.12f, 0), {0.23f, 0.04f, 0.23f});
        box(p + glm::vec3(0, 0.16f, 0), {0.13f, 0.04f, 0.13f});
    }

    Island() {
        auto& sun = lights.directional.emplace_back();
        sun.direction = {-0.65f, -0.8f, 0.45f};
        sun.color.diffuse = {0.32f, 0.46f, 0.76f};
        sun.color.specular = {0.35f, 0.42f, 0.55f};

        auto& key = lights.spots.emplace_back();
        key.position = {-2.6f, 4.8f, 3.8f};
        key.direction = glm::vec3(0, 2.35f, 0.6f) - key.position;
        key.setConeDegrees(12.0f, 24.0f);
        key.color.diffuse = {1.85f, 1.24f, 0.84f};
        key.color.specular = {0.6f, 0.5f, 0.3f};

        for (int i = 0; i < 11; ++i)
            box({0, 0.01f, 2.04f + i * 0.20f}, {1.22f, 0.09f, 0.187f});
        for (float x : {-0.49f, 0.49f}) {
            box({x, -0.085f, 3.04f}, {0.12f, 0.12f, 2.16f});
            lantern({x, 0.63f, 2.20f}, waterLevel);
            lantern({x, 0.52f, 3.88f}, waterLevel);
        }
        lantern({-0.59f, 0.77f, 1.15f}, 0.05f);
        lantern({ 1.27f, 0.65f, 0.60f}, 0.05f);

        // 湖上的河灯。底座恰好贴住水面。
        for (glm::vec2 p : {glm::vec2{-3.6f, 1.3f}, {-2.0f, 3.25f}, {2.8f, 1.5f},
                            {3.6f, -1.7f}, {4.55f, 0.7f}, {-4.7f, -1.65f}}) {
            box({p.x, waterLevel + 0.04f, p.y}, {0.34f, 0.08f, 0.34f});
            lantern({p.x, waterLevel + 0.23f, p.y}, waterLevel + 0.08f);
        }
    }
};

// 复用后缓冲绘制倒影。仅当窗口尺寸变化时重新分配纹理。
void copyReflection(t::Texture2D& target, int w, int h) {
    if (target.width() != w || target.height() != h) {
        t::Texture2D::Options options;
        options.wrapS = options.wrapT = GL_CLAMP_TO_EDGE;
        options.minFilter = GL_LINEAR;
        const std::vector<unsigned char> blank(std::size_t(w) * h * 4);
        target = t::Texture2D{blank.data(), w, h, GL_RGBA, options};
    }
    target.bind(2);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
}
} // namespace

int main(int argc, char** argv) try {
    bool capture = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--snapshot") capture = true;
        if (arg == "--cutout") experiment = Experiment::Cutout;
        if (arg == "--order") experiment = Experiment::Order;
        if (arg == "--write") experiment = Experiment::DepthWrite;
    }
    tutorial::GlfwContext context;
    if (!context) return 1;
    glfwWindowHint(GLFW_SAMPLES, 4);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    tutorial::Window window{"Windmill Blending", 1440, 680, capture};
    if (!window) return 1;
    if (!capture) {
        updateTitle(window.get());
        glfwSetInputMode(window.get(), GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        glfwSetCursorPosCallback(window.get(), mouseCallback);
        glfwSetScrollCallback(window.get(), [](GLFWwindow*, double, double y) {
            camera.processMouseScroll(float(y));
        });
        glfwSetKeyCallback(window.get(), keyCallback);
    }

    const auto lighting = t::Program::fromFiles(SHADER_DIR "/0.test_min/1.cast_spot_light.vs",
                                                SHADER_DIR "/0.test_min/1.cast_spot_light.fs");
    const auto lake = t::Program::fromFiles(SHADER_DIR "/3.model_loading/windmill/lake.vs",
                                            SHADER_DIR "/3.model_loading/windmill/lake.fs");
    const auto lamp = t::Program::fromFiles(SHADER_DIR "/3.model_loading/windmill/lamp.vs",
                                            SHADER_DIR "/3.model_loading/windmill/lamp.fs");
    const auto glass = t::Program::fromFiles(
        SHADER_DIR "/4.advanced_opengl/3.2.blending_sort/3.2.blending.vs",
        SHADER_DIR "/4.advanced_opengl/3.2.blending_sort/windmill.fs");
    if (!lighting || !lake || !lamp || !glass) return 1;

    // 载入一次就能反复绘制。Model 持有所有子网格、节点变换和材质纹理。
    const auto windmill = t::ModelLoader::load(MODEL_DIR "/windmill/windmill.obj");
    // 两片平行的窗玻璃，共用矩形几何（位置 + UV）。局部 +Z 是窗面法线。
    constexpr float vertices[] = {
        -1, -1.3f, 0,  0, 0,    1, -1.3f, 0,  1, 0,
        -1,  1.3f, 0,  0, 1,    1,  1.3f, 0,  1, 1,
    };
    const t::Mesh pane{vertices, sizeof(vertices), {
        {0, 3, 5 * sizeof(float), 0}, {1, 2, 5 * sizeof(float), 3 * sizeof(float)},
    }};
    const auto rotation = glm::rotate(glm::mat4(1), glm::radians(26.5f), {0, 1, 0});
    const glm::vec3 normal = glm::vec3(rotation[2]);
    struct Pane { glm::vec3 center, tint; };
    std::array<Pane, 2> panes{{
        {{1.19f, 1.92f, 3.11f}, {0.03f, 0.81f, 0.96f}}, // 初始视角近处的蓝窗
        {{1.59f, 2.12f, 1.75f}, {1.00f, 0.29f, 0.12f}}, // 远处的橙窗
    }};
    const Island island;
    const t::Mesh cube{t::cubeVertices, sizeof(t::cubeVertices), {
        {0, 3, 8 * sizeof(float), 0},
        {1, 3, 8 * sizeof(float), 3 * sizeof(float)},
        {2, 2, 8 * sizeof(float), 6 * sizeof(float)},
    }};
    constexpr float corners[] = {-1,-1, 1,-1, -1,1, 1,1};
    const t::Mesh quad{corners, sizeof(corners), {{0, 2, 2 * sizeof(float), 0}}};
    const unsigned char oak[] = {142, 86, 58, 255}, matte[] = {21, 18, 15, 255};
    const t::Texture2D wood{oak, 1, 1, GL_RGBA}, finish{matte, 1, 1, GL_RGBA};
    t::Texture2D reflection{t::NoCreate};

    // 光源位置和颜色固定，只上传一次。容量与 1.cast_spot_light.fs 一致。
    lighting.use();
    lighting.setVec3("globalAmbient", {0.28f, 0.32f, 0.48f});
    const auto& lights = island.lights;
    const auto dirs = t::setLightArray(lighting, "dirLights", "dirLightCount", lights.directional, 1);
    const auto points = t::setLightArray(lighting, "pointLights", "pointLightCount", lights.points, 20);
    const auto spots = t::setLightArray(lighting, "spotLights", "spotLightCount", lights.spots, 2);
    const auto mirror = glm::scale(glm::translate(glm::mat4(1), {0, 2 * waterLevel, 0}), {1, -1, 1});

    glClearDepth(1.0);
    glDepthFunc(GL_LESS); // 只有比深度缓冲中记录的值更小的片段才通过
    glClearColor(0, 0, 0, 0);
    double previous = glfwGetTime();
    while (!window.shouldClose() && !window.keyPressed(GLFW_KEY_ESCAPE)) {
        window.pollEvents();
        const auto [w, h] = window.framebufferSize();
        const int half = w / 2;
        if (half <= 0 || h <= 0) {
            glfwWaitEvents();
            continue;
        }
        const double now = glfwGetTime();
        moveCamera(window, std::min(float(now - previous), 0.1f));
        previous = now;

        const auto projection = glm::perspective(glm::radians(camera.fov()), float(half) / h, nearPlane, farPlane);
        const auto view = camera.viewMatrix();
        const auto eye = camera.position();
        lighting.use();
        lighting.setInt("dirLightCount", skyLight ? int(dirs) : 0);
        lighting.setInt("pointLightCount", lanterns ? int(points) : 0);
        lighting.setInt("spotLightCount", spotlight ? int(spots) : 0);
        lighting.setMat4("projection", projection);

        auto drawIsland = [&](const glm::mat4& sceneView, glm::vec3 sceneEye) {
            lighting.use();
            lighting.setMat4("view", sceneView);
            lighting.setVec3("viewPos", sceneEye);
            windmill.draw(lighting);

            // Model::draw 会绑定模型自己的材质，切到栈桥时需要重新绑定。
            t::setMaterial(lighting, t::TexturedMaterial{0, 1, 24.0f});
            wood.bind(0);
            finish.bind(1);
            for (const auto& piece : island.timber) {
                lighting.setMat4("model", piece.modelMatrix());
                cube.draw();
            }

            lamp.use();
            lamp.setMat4("projection", projection);
            lamp.setMat4("view", sceneView);
            lamp.setInt("enabled", lanterns);
            lamp.setInt("halo", false);
            for (const auto& light : island.lights.points) {
                lamp.setVec3("center", light.position);
                cube.draw();
            }
            if (!lanterns) return;
            // 光晕只叠加颜色，不覆盖深度或倒影纹理的透明度。
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
            lamp.setInt("halo", true);
            for (const auto& light : island.lights.points) {
                lamp.setVec3("center", light.position);
                quad.draw(GL_TRIANGLE_STRIP);
            }
            glDisable(GL_BLEND);
            glDepthMask(GL_TRUE);
        };

        // 倒影不参与实验。两侧共用同一张倒影纹理。
        glEnable(GL_DEPTH_TEST);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glViewport(0, 0, half, h);
        drawIsland(view * mirror, glm::vec3(mirror * glm::vec4(eye, 1)));
        copyReflection(reflection, half, h);

        // 两侧先画相同的天空、湖面和风车岛。光晕使用加法混合，玻璃另设混合因子。
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDisable(GL_DEPTH_TEST);
        lake.use();
        lake.setMat4("invViewProjection", glm::inverse(projection * glm::mat4(glm::mat3(view))));
        lake.setVec3("eye", eye);
        lake.setFloat("waterLevel", waterLevel);
        lake.setFloat("time", capture ? 0.0f : float(now));
        lake.setInt("reflection", 2);
        glViewport(w - half, 0, half, h);
        quad.draw(GL_TRIANGLE_STRIP);
        glViewport(0, 0, half, h);
        quad.draw(GL_TRIANGLE_STRIP);

        glEnable(GL_DEPTH_TEST);
        drawIsland(view, eye);
        glViewport(w - half, 0, half, h);
        drawIsland(view, eye);

        // ① 两窗平行，按眼睛到各自平面的垂直距离从远到近排序。
        // 视角绕到背面后，蓝窗与橙窗的前后关系会交换。
        auto distanceToPlane = [&](const Pane& p) {
            return std::abs(glm::dot(eye - p.center, normal));
        };
        if (distanceToPlane(panes[0]) < distanceToPlane(panes[1]))
            std::swap(panes[0], panes[1]);

        glass.use();
        glass.setMat4("projection", projection);
        glass.setMat4("view", view);
        glass.setFloat("opacity", alphaPercent / 100.0f);
        for (int side = 0; side < 2; ++side) {
            const bool right = side == 1;
            glViewport(right ? w - half : 0, 0, half, h);

            // ② 每组只改变一个条件。默认采用右侧 F3 的常规透明绘制设置。
            bool cutout = true, blend = true, farFirst = true, writeDepth = false;
            switch (experiment) {
                case Experiment::Cutout:     // F1：是否丢弃完全透明的边角
                    blend = false;
                    writeDepth = true;
                    cutout = right;
                    break;
                case Experiment::Blend:      // F2：是否混合玻璃和背景的颜色
                    blend = right;
                    break;
                case Experiment::Order:      // F3：近窗先画还是远窗先画
                    farFirst = right;
                    break;
                case Experiment::DepthWrite: // F4：故意先画近窗，观察它写深度的后果
                    farFirst = false;
                    writeDepth = !right;
                    break;
            }
            glass.setInt("cutout", cutout);
            if (blend) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            } else {
                glDisable(GL_BLEND);
            }

            // ③ 透明物体仍要被前方的不透明物体遮挡。
            glDepthMask(writeDepth ? GL_TRUE : GL_FALSE); // 深度测试保持开启
            for (int i = 0; i < 2; ++i) {
                const auto& p = panes[farFirst ? i : 1 - i];
                glass.setMat4("model", glm::translate(glm::mat4(1), p.center) * rotation);
                glass.setVec3("tint", p.tint);
                pane.draw(GL_TRIANGLE_STRIP);
            }
        }
        // ④ 恢复写入，否则下一帧 glClear 无法清除深度缓冲。
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);

        if (capture) {
            tutorial::saveSnapshot("windmill_blending.ppm", w, h);
            break;
        }
        window.swapBuffers();
    }
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "CG_Lab: %s\n", e.what());
    return 1;
}
