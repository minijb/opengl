#pragma once

#include "gl_mesh.hpp"
#include "gl_program.hpp"
#include "gl_texture.hpp"

#include <cstddef>
#include <vector>

namespace tutorial::gl {

struct ModelMaterial {
    std::size_t diffuseIndex;   // 在 Model 的纹理表中查找资源
    std::size_t specularIndex;
    float shininess = 32.0f;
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
    void draw(const Program& program, const glm::mat4& world = glm::mat4(1.0f),
              bool reverseOrder = false) const {
        // 所有实例共用这两个纹理单元，绘制每个实例时再绑定材质选中的纹理。
        constexpr int diffuseUnit = 0;
        constexpr int specularUnit = 1;
        program.setInt("material.diffuse", diffuseUnit);
        program.setInt("material.specular", specularUnit);

        // 只改变提交次序，保留每个子网格内部的三角形和材质。
        for (std::size_t i = 0; i < instances_.size(); ++i) {
            const auto& instance = instances_[reverseOrder ? instances_.size() - 1 - i : i];
            const auto& part = meshes_[instance.meshIndex];
            const auto& material = materials_[part.materialIndex];
            program.setMat4("model", world * instance.nodeToModel);
            program.setFloat("material.shininess", material.shininess);
            textures_[material.diffuseIndex].bind(diffuseUnit);
            textures_[material.specularIndex].bind(specularUnit);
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
