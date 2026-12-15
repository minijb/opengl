#pragma once

#include "gl_lighting.hpp"
#include "gl_mesh.hpp"
#include "gl_texture.hpp"

#include <cstddef>
#include <vector>

namespace tutorial::gl {

struct ModelMaterial {
    std::size_t diffuseIndex;   // 在 Model 的纹理表中查找资源
    std::size_t specularIndex;
    TexturedMaterial settings;  // 着色器看到的是纹理单元号和高光指数
};

struct SubMesh {
    Mesh geometry;
    std::size_t materialIndex;
};

// 同一个 SubMesh 可以出现在多个节点中，每次绘制只需记录索引和变换。
struct MeshInstance {
    std::size_t meshIndex;
    glm::mat4 nodeToModel;
};

class Model {
public:
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;
    Model(Model&&) noexcept = default;
    Model& operator=(Model&&) noexcept = default;

    // 调用方先 program.use()，设置 view、projection 和光源。
    void draw(const Program& program, const glm::mat4& world = glm::mat4(1.0f)) const {
        for (const auto& instance : instances_) {
            const auto& part = meshes_[instance.meshIndex];
            const auto& material = materials_[part.materialIndex];
            program.setMat4("model", world * instance.nodeToModel);
            setMaterial(program, material.settings);
            textures_[material.diffuseIndex].bind(material.settings.diffuseUnit);
            textures_[material.specularIndex].bind(material.settings.specularUnit);
            part.geometry.draw();
        }
    }

    [[nodiscard]] const auto& meshes() const { return meshes_; }
    [[nodiscard]] const auto& instances() const { return instances_; }
    [[nodiscard]] const auto& materials() const { return materials_; }
    [[nodiscard]] const auto& textures() const { return textures_; }
    [[nodiscard]] glm::vec3 center() const { return (min_ + max_) * 0.5f; }
    [[nodiscard]] float radius() const { return glm::length(max_ - min_) * 0.5f; }

private:
    friend class ModelLoader;
    Model() = default;

    std::vector<Texture2D> textures_;
    std::vector<ModelMaterial> materials_;
    std::vector<SubMesh> meshes_;
    std::vector<MeshInstance> instances_;
    glm::vec3 min_{0.0f}, max_{0.0f}; // 模型空间包围盒，包含全部节点变换
};

} // namespace tutorial::gl
