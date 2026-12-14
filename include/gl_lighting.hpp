#pragma once

// 光照数据按用途组合, 上传时展开成 GLSL 的字段名。
// 调用 setMaterial / setLight 前先绑定 program。逐字段上传不依赖 std140 布局。

#include "gl_program.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace tutorial::gl {

// 材质: 表面对三类光的反射能力。默认值 = 教程 3.1 的珊瑚橙材质。
struct Material {
    glm::vec3 ambient   = glm::vec3(1.0f, 0.5f, 0.31f);  // 环境光反射率(常取 = diffuse)
    glm::vec3 diffuse   = glm::vec3(1.0f, 0.5f, 0.31f);  // 漫反射反射率(物体"本色")
    glm::vec3 specular  = glm::vec3(0.5f, 0.5f, 0.5f);   // 镜面高光颜色(常为白/灰)
    float     shininess = 32.0f;                          // 高光锐度(2^n 档: 2/4/.../256)
};

// 贴图材质(4.x lighting_maps): shader 里的 Material 用 sampler2D 取代了 vec3。
//   4.1: struct Material { sampler2D diffuse; vec3 specular; float shininess; };
//   4.2: struct Material { sampler2D diffuse; sampler2D specular; float shininess; };
// sampler uniform 存的是【纹理单元编号】, 不是纹理 id —— 所以这里存 int 单元号,
// 由调用者负责把对应贴图 bind 到该单元(见 gl_texture.hpp 的 bind(unit))。
struct TexturedMaterial {
    int   diffuseUnit  = 0;      // 漫反射贴图挂在哪号纹理单元
    int   specularUnit = 1;      // 镜面贴图挂在哪号纹理单元
    float shininess    = 64.0f;  // 高光锐度(教程 4.2 用 64)
};

struct LightColor {
    glm::vec3 ambient{0.2f};
    glm::vec3 diffuse{0.5f};
    glm::vec3 specular{1.0f};

    void setColor(const glm::vec3& color) {
        ambient = color * 0.2f;
        diffuse = color * 0.5f;
        specular = glm::vec3(1.0f);
    }
};

struct Attenuation {
    float constant = 1.0f;
    float linear = 0.09f;
    float quadratic = 0.032f;
};

struct DirectionalLight {
    glm::vec3 direction{-0.2f, -1.0f, -0.3f};
    LightColor color;
};

struct PointLight {
    glm::vec3 position{1.2f, 1.0f, 2.0f};
    LightColor color;
    Attenuation attenuation;
};

using Light = PointLight;

struct SpotLight {
    glm::vec3 position{1.2f, 1.0f, 2.0f};
    glm::vec3 direction{-0.2f, -1.0f, -0.3f};
    LightColor color;
    Attenuation attenuation;

    SpotLight() { setConeDegrees(12.5f, 17.5f); }

    // 输入相对光轴的半角。着色器用两个余弦的差作分母。
    void setConeDegrees(float inner, float outer) {
        if (!(0.0f <= inner && inner < outer && outer <= 90.0f))
            throw std::invalid_argument("Expected 0 <= inner < outer <= 90 degrees");
        const float a = glm::cos(glm::radians(inner));
        const float b = glm::cos(glm::radians(outer));
        if (!(a > b))
            throw std::invalid_argument("Cone angles too close for float precision");
        innerCos_ = a;
        outerCos_ = b;
    }

    [[nodiscard]] float innerCos() const { return innerCos_; }
    [[nodiscard]] float outerCos() const { return outerCos_; }

private:
    float innerCos_;
    float outerCos_;
};

// 每类光源的数量由对应的 vector.size() 给出。
struct SceneLights {
    std::vector<DirectionalLight> directional;
    std::vector<PointLight> points;
    std::vector<SpotLight> spots;
};

inline void setMaterial(const Program& program, const Material& m) {
    program.setVec3("material.ambient",    m.ambient);
    program.setVec3("material.diffuse",    m.diffuse);
    program.setVec3("material.specular",   m.specular);
    program.setFloat("material.shininess", m.shininess);
}

// 材质(贴图版, 重载)
inline void setMaterial(const Program& program, const TexturedMaterial& m) {
    program.setInt("material.diffuse",   m.diffuseUnit);
    program.setInt("material.specular",  m.specularUnit);
    program.setFloat("material.shininess", m.shininess);
}

inline void setLightColor(const Program& program, const std::string& prefix, const LightColor& color) {
    // 旧版单灯着色器使用每盏灯的环境光，多光源着色器使用 globalAmbient。
    const auto ambientName = prefix + ".ambient";
    if (program.uniform(ambientName) >= 0)
        program.setVec3(ambientName, color.ambient);
    program.setVec3(prefix + ".diffuse", color.diffuse);
    program.setVec3(prefix + ".specular", color.specular);
}

inline void setAttenuation(const Program& program, const std::string& prefix, const Attenuation& a) {
    program.setFloat(prefix + ".constant", a.constant);
    program.setFloat(prefix + ".linear", a.linear);
    program.setFloat(prefix + ".quadratic", a.quadratic);
}

inline void setLight(const Program& program, const std::string& prefix, const DirectionalLight& l) {
    program.setVec3(prefix + ".direction", l.direction);
    setLightColor(program, prefix, l.color);
}

inline void setLight(const Program& program, const std::string& prefix, const PointLight& l) {
    program.setVec3(prefix + ".position", l.position);
    setLightColor(program, prefix, l.color);
    setAttenuation(program, prefix, l.attenuation);
}

inline void setLight(const Program& program, const std::string& prefix, const SpotLight& l) {
    program.setVec3(prefix + ".position", l.position);
    program.setVec3(prefix + ".direction", l.direction);
    program.setFloat(prefix + ".cutOff", l.innerCos());
    program.setFloat(prefix + ".outerCutOff", l.outerCos());
    setLightColor(program, prefix, l.color);
    setAttenuation(program, prefix, l.attenuation);
}

// 数量和数组使用同一个上限。即使本帧没有灯，也要把数量更新为 0。
template<class LightType>
std::size_t setLightArray(const Program& program, const std::string& arrayName,
                          const std::string& countName, const std::vector<LightType>& lights,
                          std::size_t capacity) {
    const auto count = std::min(lights.size(), capacity);
    program.setInt(countName, static_cast<int>(count));
    for (std::size_t i = 0; i < count; ++i) {
        setLight(program, arrayName + "[" + std::to_string(i) + "]", lights[i]);
    }
    return count;
}

// ─── 过渡兼容: 4.2 的 main.cpp 调用二参 setLight(program, light) ──────────
inline void setLight(const Program& program, const PointLight& l) {
    setLight(program, "light", l);
}

} // namespace tutorial::gl
