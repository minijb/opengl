#include "gl_model_loader.hpp"
#include "window.hpp"

#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <type_traits>

namespace t = tutorial::gl;
static_assert(!std::is_copy_constructible_v<t::Model>);
static_assert(std::is_nothrow_move_constructible_v<t::Model>);

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

int main() try {
    tutorial::GlfwContext context;
    require(context.valid(), "GLFW init failed");
    tutorial::Window window{"ModelTests", 128, 128, true};
    require(window.valid(), "OpenGL context failed");
    bool rejected = false;
    try {
        (void)t::ModelLoader::load(MODEL_DIR "/nonexistent.obj");
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    require(rejected, "Missing file must fail");

    {
        const auto model = t::ModelLoader::load(MODEL_DIR "/instances.gltf");
        require(model.meshes().size() == 1 && model.instances().size() == 2, "Mesh reuse failed");
        const auto& mesh = model.meshes().front().geometry;
        require(mesh.vertexCount() == 3 && mesh.indexCount() == 3, "Unexpected triangle");
        require(glm::distance(model.center(), glm::vec3(0, 0.15f, 0)) < 1e-5f, "Bounds mismatch");
        for (const auto& instance : model.instances()) {
            const glm::vec3 p = instance.nodeToModel[3];
            require(std::abs(std::abs(p.x) - 0.5f) < 1e-5f, "Wrong parent/child order");
        }

        // 实际绘制并读回像素，检测矩阵、纹理单元和索引是否一起生效。
        auto program = t::Program::fromFiles(SHADER_DIR "/0.test_min/1.cast_spot_light.vs",
                                             SHADER_DIR "/0.test_min/1.cast_spot_light.fs");
        require(program.valid(), "Shader failed");
        program.use();
        program.setMat4("view", glm::mat4(1));
        program.setMat4("projection", glm::mat4(1));
        program.setVec3("globalAmbient", glm::vec3(1));
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        model.draw(program);
        const auto [w, h] = window.framebufferSize();
        auto bright = [h](int x) {
            unsigned char pixel[4]{};
            glReadPixels(x, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
            return pixel[0] > 64;
        };
        require(bright(w/4) && !bright(w/2) && bright(3*w/4), "Expected two separate triangles");

        // 4×4 渐变贴图的左上角偏蓝，左下角偏红。采样两个 texel 的中心附近。
        const auto quad = t::ModelLoader::load(MODEL_DIR "/quad.obj");
        const auto& card = quad.meshes().at(0).geometry;
        require(card.vertexCount() == 4 && card.indexCount() == 6, "Quad triangulation failed");
        const auto& mat = quad.materials().at(0);
        require(quad.textures().at(mat.diffuseIndex).width() == 4 &&
                quad.textures().at(mat.specularIndex).width() == 8, "Wrong material slots");
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        quad.draw(program);
        unsigned char top[4]{}, bottom[4]{};
        glReadPixels(w/8, 7*h/8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, top);
        glReadPixels(w/8, h/8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, bottom);
        require(top[2] > top[0] && bottom[0] > bottom[2], "UV orientation or sampler mismatch");
    }
    {
        const auto model = t::ModelLoader::load(MODEL_DIR "/windmill/windmill.obj");
        require(model.materials().size() > 2, "Expected multiple materials");
        std::size_t textured = 0, triangles = 0;
        for (const auto& texture : model.textures())
            if (texture.width() > 1) ++textured;
        require(textured == 1, "Expected one shared checker texture");
        std::size_t users = 0;
        for (const auto& material : model.materials())
            if (model.textures().at(material.diffuseIndex).width() > 1) ++users;
        require(users >= 2, "Two materials must use the same map");
        for (const auto& part : model.meshes()) {
            require(part.geometry.indexCount() % 3 == 0, "Non-triangle indices");
            triangles += part.geometry.indexCount() / 3;
        }
        std::printf("Windmill: %zu meshes, %zu materials, %zu textures, %zu triangles\n",
                    model.meshes().size(), model.materials().size(), model.textures().size(), triangles);
    }
    require(glGetError() == GL_NO_ERROR, "Unexpected OpenGL error");
    std::puts("Model checks passed");
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "ModelTests: %s\n", e.what());
    return 1;
}
