#include "gl_lighting.hpp"
#include "gl_model_loader.hpp"
#include "window.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string_view>

namespace t = tutorial::gl;

namespace {
// 从后缓冲读出这一帧。PPM 从顶行开始，OpenGL 的原点在左下角。
void snapshot(int width, int height) {
    std::vector<unsigned char> rgb(std::size_t(width) * height * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    std::ofstream file("model.ppm", std::ios::binary);
    file << "P6\n" << width << ' ' << height << "\n255\n";
    for (int y = height - 1; y >= 0; --y)
        file.write(reinterpret_cast<const char*>(rgb.data() + y * width * 3), width * 3);
    if (!file || glGetError() != GL_NO_ERROR) throw std::runtime_error("Snapshot failed");
}

struct Orbit {
    float yaw = 24, pitch = 16, distance = 2.65f;

    void update(const tutorial::Window& window, float dt) {
        yaw += 65 * dt * (window.keyPressed(GLFW_KEY_D) - window.keyPressed(GLFW_KEY_A));
        pitch += 55 * dt * (window.keyPressed(GLFW_KEY_W) - window.keyPressed(GLFW_KEY_S));
        pitch = std::clamp(pitch, -85.0f, 85.0f);
        distance += 2 * dt * (window.keyPressed(GLFW_KEY_MINUS) - window.keyPressed(GLFW_KEY_EQUAL));
        distance = std::clamp(distance, 1.05f, 8.0f);
        if (window.keyPressed(GLFW_KEY_R)) *this = Orbit{};
    }

    glm::vec3 eye() const {
        const float a = glm::radians(yaw), b = glm::radians(pitch);
        return distance * glm::vec3(std::sin(a) * std::cos(b), std::sin(b), std::cos(a) * std::cos(b));
    }
};
} // namespace

int main(int argc, char** argv) try {
    const bool capture = argc > 1 && std::string_view(argv[1]) == "--snapshot";
    const int first = capture ? 2 : 1;
    const auto path = argc > first ? std::filesystem::path(argv[first])
                                   : std::filesystem::path(MODEL_DIR "/windmill/windmill.obj");
    tutorial::GlfwContext context;
    if (!context) return 1;
    tutorial::Window window{"Model | WASD orbit | +/- zoom | Space wireframe | R reset | Esc",
                            960, 800, capture};
    if (!window) return 1;
    const auto program = t::Program::fromFiles(SHADER_DIR "/0.test_min/1.cast_spot_light.vs",
                                                SHADER_DIR "/0.test_min/1.cast_spot_light.fs");
    if (!program) return 1;
    const auto model = t::ModelLoader::load(path);
    std::printf("%zu meshes, %zu instances, %zu materials, %zu textures\n",
                model.meshes().size(), model.instances().size(),
                model.materials().size(), model.textures().size());
    // 先平移中心到原点，再把包围球半径缩放到 1，方便切换不同尺寸的模型。
    const auto world = glm::scale(glm::mat4(1), glm::vec3(1 / model.radius())) *
                       glm::translate(glm::mat4(1), -model.center());

    program.use();
    program.setVec3("globalAmbient", {0.44f, 0.48f, 0.57f});
    t::DirectionalLight sun;
    sun.direction = {0.55f, -0.85f, -0.65f};
    sun.color.diffuse = {0.83f, 0.76f, 0.61f};
    sun.color.specular = glm::vec3(0.55f);
    t::setLight(program, "dirLights[0]", sun);
    program.setInt("dirLightCount", 1);
    t::PointLight rim;
    rim.position = {1.2f, 1.0f, -1.3f};
    rim.color.diffuse = {0.40f, 0.57f, 0.75f};
    t::setLight(program, "pointLights[0]", rim);
    program.setInt("pointLightCount", 1);
    glEnable(GL_DEPTH_TEST);
    glClearColor(0.055f, 0.105f, 0.16f, 1.0f);

    Orbit orbit;
    double previous = glfwGetTime();
    while (!window.shouldClose() && !window.keyPressed(GLFW_KEY_ESCAPE)) {
        window.pollEvents();
        const double now = glfwGetTime();
        orbit.update(window, static_cast<float>(now - previous));
        previous = now;
        const auto [w, h] = window.framebufferSize();
        if (w <= 0 || h <= 0) {
            glfwWaitEvents();
            continue;
        }
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glPolygonMode(GL_FRONT_AND_BACK, window.keyPressed(GLFW_KEY_SPACE) ? GL_LINE : GL_FILL);
        const auto eye = orbit.eye();
        program.setVec3("viewPos", eye);
        program.setMat4("view", glm::lookAt(eye, glm::vec3(0), glm::vec3(0, 1, 0)));
        program.setMat4("projection", glm::perspective(glm::radians(38.0f), float(w) / h, 0.01f, 20.0f));
        model.draw(program, world);
        if (capture) {
            snapshot(w, h);
            break;
        }
        window.swapBuffers();
    }
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "ModelDemo: %s\n", e.what());
    return 1;
}
