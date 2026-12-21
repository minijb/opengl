#include "gl_model_loader.hpp"
#include "gl_vertex.hpp"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace tutorial::gl {
namespace {
namespace fs = std::filesystem;

std::string utf8(const fs::path& path) {
    const auto bytes = path.generic_u8string();
    return {bytes.begin(), bytes.end()};
}

// Assimp 按行命名 a1..a4、b1..b4 等，GLM 构造函数逐列接收数据。
glm::mat4 toGlm(const aiMatrix4x4& m) {
    return {m.a1, m.b1, m.c1, m.d1,
            m.a2, m.b2, m.c2, m.d2,
            m.a3, m.b3, m.c3, m.d3,
            m.a4, m.b4, m.c4, m.d4};
}

// ai Mesh to mesh
Mesh uploadMesh(const aiMesh& mesh) {
    if (!mesh.HasPositions() || !mesh.HasNormals() || !mesh.HasFaces())
        throw std::runtime_error("Missing positions, normals or faces");
    std::vector<Vertex> vertices;
    vertices.reserve(mesh.mNumVertices);
    for (unsigned i = 0; i < mesh.mNumVertices; ++i) {
        const auto& p = mesh.mVertices[i];
        const auto& n = mesh.mNormals[i];
        const auto uv = mesh.HasTextureCoords(0) ? mesh.mTextureCoords[0][i] : aiVector3D{};
        vertices.push_back({{p.x, p.y, p.z}, {n.x, n.y, n.z}, {uv.x, uv.y}});
    }

    std::vector<GLuint> indices;
    indices.reserve(std::size_t(mesh.mNumFaces) * 3);
    for (unsigned i = 0; i < mesh.mNumFaces; ++i) {
        const auto& face = mesh.mFaces[i];
        if (face.mNumIndices != 3)
            throw std::runtime_error("Expected triangles after triangulation");
        for (unsigned j = 0; j < 3; ++j) {
            if (face.mIndices[j] >= vertices.size())
                throw std::runtime_error("Invalid vertex index");
            indices.push_back(face.mIndices[j]);
        }
    }

    // 构造函数已完成 glBufferData，返回后两个 CPU 数组可以释放。
    return Mesh{vertices.data(), static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                indices.data(), static_cast<GLsizeiptr>(indices.size() * sizeof(GLuint)),
                GL_UNSIGNED_INT, {
                    {0, 3, sizeof(Vertex), offsetof(Vertex, position)},
                    {1, 3, sizeof(Vertex), offsetof(Vertex, normal)},
                    {2, 2, sizeof(Vertex), offsetof(Vertex, texCoords)}
                }};
}

// 高度为 0 时 mWidth 表示压缩字节数，其他情况 pcData 是 BGRA 像素。
Texture2D embeddedTexture(const aiTexture& image) {
    if (!image.pcData || !image.mWidth || image.mWidth > INT_MAX || image.mHeight > INT_MAX)
        return Texture2D{NoCreate};
    if (image.mHeight) {
        std::vector<unsigned char> rgba;
        const auto count = std::size_t(image.mWidth) * image.mHeight;
        rgba.reserve(count * 4);
        for (std::size_t i = 0; i < count; ++i) {
            const auto& p = image.pcData[i];
            rgba.insert(rgba.end(), {p.r, p.g, p.b, p.a});
        }
        return Texture2D{rgba.data(), int(image.mWidth), int(image.mHeight), GL_RGBA};
    }
    int width, height, channels;
    stbi_set_flip_vertically_on_load(0);
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels{
        stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(image.pcData),
                              int(image.mWidth), &width, &height, &channels, STBI_rgb_alpha),
        stbi_image_free};
    if (!pixels) return Texture2D{NoCreate};
    return Texture2D{pixels.get(), width, height, GL_RGBA};
}

// 缓存仅在本次加载期间使用，Model 只接收纹理所有权和稳定的整数索引。
struct TextureCache {
    const aiScene& scene;
    fs::path directory;
    std::vector<Texture2D>& textures;
    std::unordered_map<std::string, std::size_t> files;
    std::map<std::array<unsigned char, 4>, std::size_t> colors;

    std::size_t solid(aiColor3D color) {
        auto byte = [](float c) {
            return static_cast<unsigned char>(std::clamp(c, 0.0f, 1.0f) * 255.0f + 0.5f);
        };
        std::array<unsigned char, 4> pixel{byte(color.r), byte(color.g), byte(color.b), 255};
        auto [it, inserted] = colors.try_emplace(pixel, textures.size());
        if (inserted) textures.emplace_back(pixel.data(), 1, 1, GL_RGBA);
        return it->second;
    }

    std::size_t resolve(const aiMaterial& material, aiTextureType type, aiColor3D fallback) {
        aiString name;
        if (material.GetTexture(type, 0, &name) != AI_SUCCESS)
            return solid(fallback);

        const auto* embedded = scene.GetEmbeddedTexture(name.C_Str());
        std::string relative = name.C_Str();
        std::replace(relative.begin(), relative.end(), '\\', '/');
        const auto key = embedded ? "embedded:" + relative
                                  : utf8((directory / fs::u8path(relative)).lexically_normal());
        if (auto it = files.find(key); it != files.end()) return it->second;

        // ReadFile 已翻转 UV，所有图像都保持解码时的行顺序。
        auto texture = embedded ? embeddedTexture(*embedded)
                                : Texture2D::fromFile(key, {.flipVertically = false, .forceRGBA = true});
        if (!texture) {
            std::fprintf(stderr, "Using material color for missing texture: %s\n", key.c_str());
            return solid(fallback);
        }
        const auto index = textures.size();
        textures.push_back(std::move(texture));
        files.emplace(key, index);
        return index;
    }

    ModelMaterial read(const aiMaterial& material) {
        aiColor3D diffuse{0.8f, 0.8f, 0.8f}, specular{0, 0, 0};
        material.Get(AI_MATKEY_COLOR_DIFFUSE, diffuse);
        material.Get(AI_MATKEY_COLOR_SPECULAR, specular);
        ModelMaterial result{resolve(material, aiTextureType_DIFFUSE, diffuse),
                             resolve(material, aiTextureType_SPECULAR, specular)};
        float shininess = 0.0f;
        if (material.Get(AI_MATKEY_SHININESS, shininess) == AI_SUCCESS &&
            std::isfinite(shininess) && shininess > 0)
            result.shininess = shininess;
        return result;
    }
};
} // namespace

Model ModelLoader::load(const std::filesystem::path& file) {
    Assimp::Importer importer;
    const auto path = utf8(file);
    const auto* scene = importer.ReadFile(path, aiProcess_Triangulate | aiProcess_SortByPType |
        aiProcess_GenNormals | aiProcess_JoinIdenticalVertices | aiProcess_FlipUVs |
        aiProcess_ValidateDataStructure);
    if (!scene || !scene->mRootNode || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE))
        throw std::runtime_error("Cannot load " + path + ": " + importer.GetErrorString());

    Model model;
    TextureCache cache{*scene, file.parent_path(), model.textures_};
    std::unordered_map<unsigned, std::size_t> meshIndices, materialIndices; // key : assimp index , value : model._xxx index
    model.min_ = glm::vec3((std::numeric_limits<float>::max)());
    model.max_ = -model.min_;

    // 第一次遇到某个网格才上传，之后复用。节点表仍保留每一次引用。
    auto visit = [&](auto& self, const aiNode& node, const glm::mat4& parent) -> void {
        const auto transform = parent * toGlm(node.mTransformation);
        for (unsigned i = 0; i < node.mNumMeshes; ++i) { // 将所有的 mesh 进行创建
            const auto id = node.mMeshes[i];
            const auto& mesh = *scene->mMeshes[id];
            if (!(mesh.mPrimitiveTypes & aiPrimitiveType_TRIANGLE)) continue;

            auto [part, firstMesh] = meshIndices.try_emplace(id, model.meshes_.size());
            if (firstMesh) {
                const auto mat = mesh.mMaterialIndex;
                auto [entry, firstMaterial] = materialIndices.try_emplace(mat, model.materials_.size());
                if (firstMaterial)
                    model.materials_.push_back(cache.read(*scene->mMaterials[mat]));
                model.meshes_.push_back({uploadMesh(mesh), entry->second});
            }
            model.instances_.push_back({part->second, transform});

            // 自动取景需要包含每个实例在模型空间中的实际位置。
            for (unsigned j = 0; j < mesh.mNumVertices; ++j) {
                const auto& v = mesh.mVertices[j];
                const glm::vec3 p{transform * glm::vec4(v.x, v.y, v.z, 1.0f)};
                model.min_ = glm::min(model.min_, p);
                model.max_ = glm::max(model.max_, p);
            }
        }
        for (unsigned i = 0; i < node.mNumChildren; ++i)
            self(self, *node.mChildren[i], transform);
    };
    visit(visit, *scene->mRootNode, glm::mat4(1.0f));
    if (model.instances_.empty() || !std::isfinite(model.radius()) || model.radius() <= 0)
        throw std::runtime_error("No drawable triangle geometry in " + path);
    return model;
}

} // namespace tutorial::gl
