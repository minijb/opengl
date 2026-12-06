#pragma once

// ============================================================================
// Material / Light —— 光照模型的 CPU 端数据镜像(与 shader 里的 struct 一一对应)
//
// 3.2 开始, 材质与光源的字段越来越多(4 + 4 = 8 个 uniform), 逐个裸写
//   setVec3("material.xxx", ...) 又长又容易传错顺序。于是把 shader 里的
//     struct Material { vec3 ambient; vec3 diffuse; vec3 specular; float shininess; };
//     struct Light    { vec3 position; vec3 ambient; vec3 diffuse; vec3 specular; };
// 在 C++ 侧原样复刻成普通 struct, 再配两个"摊开"函数:
//     setMaterial(program, m) / setLight(program, l)
//
// 4.x 光照贴图把 Material 的 vec3 换成了 sampler2D → 于是有第二个
// TexturedMaterial(存纹理单元号), setMaterial 用重载区分两者。
//
// 5.x 光投射器(light casters) 把单一 Light 拆成三种形状, 字段各不相同:
//     DirectionalLight = direction + 三色                                  (5.1 平行光)
//     PointLight       = position + 衰减三系数 + 三色                      (5.2 点光)
//     SpotLight        = position + direction + cutOff/outerCutOff + 衰减 + 三色 (5.3/5.4 聚光)
// 这正是 LearnOpenGL 第 6 章(多光源)着色器里的做法: shader 里就是
// DirLight / PointLight / SpotLight 三个独立 struct + 三个 Calc* 函数,
// main 里把三份结果相加。三个 struct 各自带自己的 ambient/diffuse/specular
// (与 GLSL 完全一致地重复), 而不是"一个大 struct + type 枚举"——
// 因为三种光源不是一种东西的三种取值, 而是三种形状; 第 6 章要同屏共存时,
// 编译期就分清了哪些字段生效, 不用运行时判断。
//
// setter 带 prefix: setLight(program, "light", l) / setLight(program, "pointLights[0]", l),
// 第 5 章单光源与第 6 章多光源共用同一套函数。
//
// 为什么是普通 struct(而不是 class / map / vector):
//   * 字段固定、编译期已知 → struct 聚合类型, 零开销、可整体传参;
//   * 字段名与 GLSL 成员一一对应 → setter 是机械的 "light." + 字段名;
//   * 可扩展: 第 6 章多光源直接多实例化几个即可。
//
// ⚠ 边界(将来 UBO): 这里走"每个字段单独 setVec3/setFloat"的经典路径, 不依赖
//   内存布局。将来若换 layout(std140) + UBO 整块上传, vec3 的基础对齐是 16 字节
//   而非 12, 这个裸 struct 不能直接 memcpy, 需要另建 std140 对齐版本。
// ============================================================================

#include "gl_program.hpp"

#include <glm/glm.hpp>

#include <string>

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

// ============================================================================
// 5.x 三种光源(与 5.1–5.4 / 6 章 shader 里的 struct 一一对应)
// 三色(ambient/diffuse/specular)在每个 struct 里重复, 与 GLSL 保持一致。
// ============================================================================

// 5.1 平行光: 光源视为无限远 → 无位置、无衰减, 只有方向(所有光线互相平行)。
struct DirectionalLight {
    glm::vec3 direction = glm::vec3(-0.2f, -1.0f, -0.3f);  // 光线方向(指向光源的反向)
    glm::vec3 ambient   = glm::vec3(0.2f, 0.2f, 0.2f);     // 环境光强度(弱)
    glm::vec3 diffuse   = glm::vec3(0.5f, 0.5f, 0.5f);     // 漫反射强度(主色)
    glm::vec3 specular  = glm::vec3(1.0f, 1.0f, 1.0f);     // 镜面强度(常为满强度)

    // 从一个"基础色"派生三种强度(LearnOpenGL 1.colors 的经典比例):
    //   ambient  = 主色 × 0.2 / diffuse = 主色 × 0.5 / specular = 白
    void setColor(const glm::vec3& color) {
        ambient  = color * 0.2f;
        diffuse  = color * 0.5f;
        specular = glm::vec3(1.0f);
    }
};

// 5.2 点光: 位置 + 距离衰减 1 / (constant + linear·d + quadratic·d²)。
// 三系数来自 LearnOpenGL 的衰减速查表(覆盖约 50 距离的表项)。
struct PointLight {
    glm::vec3 position  = glm::vec3(1.2f, 1.0f, 2.0f);   // 世界坐标位置
    glm::vec3 ambient   = glm::vec3(0.2f, 0.2f, 0.2f);
    glm::vec3 diffuse   = glm::vec3(0.5f, 0.5f, 0.5f);
    glm::vec3 specular  = glm::vec3(1.0f, 1.0f, 1.0f);
    float constant  = 1.0f;    // 常数项(保证近距离不除零/不爆)
    float linear    = 0.09f;   // 一次项(中距离主导)
    float quadratic = 0.032f;  // 二次项(远距离主导)

    void setColor(const glm::vec3& color) {
        ambient  = color * 0.2f;
        diffuse  = color * 0.5f;
        specular = glm::vec3(1.0f);
    }
};

// 5.3(硬边)/ 5.4(软边)聚光: 位置 + 方向 + 内外锥角 + 距离衰减。
// cutOff/outerCutOff 存【余弦】而非角度 —— 与 shader 里 dot(theta) > cutOff 的比较一致。
struct SpotLight {
    glm::vec3 position    = glm::vec3(1.2f, 1.0f, 2.0f);
    glm::vec3 direction   = glm::vec3(-0.2f, -1.0f, -0.3f);
    float cutOff          = glm::cos(glm::radians(12.5f));  // 内锥(5.3 硬边用它)
    float outerCutOff     = glm::cos(glm::radians(17.5f));  // 外锥(5.4 软边用它)
    glm::vec3 ambient     = glm::vec3(0.2f, 0.2f, 0.2f);
    glm::vec3 diffuse     = glm::vec3(0.5f, 0.5f, 0.5f);
    glm::vec3 specular    = glm::vec3(1.0f, 1.0f, 1.0f);
    float constant        = 1.0f;
    float linear          = 0.09f;
    float quadratic       = 0.032f;

    void setColor(const glm::vec3& color) {
        ambient  = color * 0.2f;
        diffuse  = color * 0.5f;
        specular = glm::vec3(1.0f);
    }
};

// ─── 过渡兼容: 4.2 的 main.cpp 还在用旧的单一 Light ──────────────────────
// 旧 Light = "没衰减的点光", 语义上就是 PointLight。
// ⚠ 写完 5.1 的 main.cpp 后, 下面这行别名 + 文末的二参 setLight 即可删除。
using Light = PointLight;

// ============================================================================
// 把 struct 摊开成 uniform。名字带 prefix(对应 shader 里 struct 的成员名)。
//   prefix 形如 "light" / "dirLight" / "pointLights[0]" / "spotLight":
//   第 5 章单光源传 "light", 第 6 章多光源传各自的 uniform 名。
// ============================================================================

// 材质(颜色版)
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

// 5.1 平行光
inline void setLight(const Program& program, const std::string& prefix, const DirectionalLight& l) {
    program.setVec3(prefix + ".direction", l.direction);
    program.setVec3(prefix + ".ambient",   l.ambient);
    program.setVec3(prefix + ".diffuse",   l.diffuse);
    program.setVec3(prefix + ".specular",  l.specular);
}

// 5.2 点光
inline void setLight(const Program& program, const std::string& prefix, const PointLight& l) {
    program.setVec3(prefix + ".position",  l.position);
    program.setVec3(prefix + ".ambient",   l.ambient);
    program.setVec3(prefix + ".diffuse",   l.diffuse);
    program.setVec3(prefix + ".specular",  l.specular);
    program.setFloat(prefix + ".constant",  l.constant);
    program.setFloat(prefix + ".linear",    l.linear);
    program.setFloat(prefix + ".quadratic", l.quadratic);
}

// 5.3/5.4 聚光
inline void setLight(const Program& program, const std::string& prefix, const SpotLight& l) {
    program.setVec3(prefix + ".position",    l.position);
    program.setVec3(prefix + ".direction",   l.direction);
    program.setFloat(prefix + ".cutOff",      l.cutOff);
    program.setFloat(prefix + ".outerCutOff", l.outerCutOff);
    program.setVec3(prefix + ".ambient",   l.ambient);
    program.setVec3(prefix + ".diffuse",   l.diffuse);
    program.setVec3(prefix + ".specular",  l.specular);
    program.setFloat(prefix + ".constant",  l.constant);
    program.setFloat(prefix + ".linear",    l.linear);
    program.setFloat(prefix + ".quadratic", l.quadratic);
}

// ─── 过渡兼容: 4.2 的 main.cpp 调用二参 setLight(program, light) ──────────
inline void setLight(const Program& program, const PointLight& l) {
    setLight(program, "light", l);
}

} // namespace tutorial::gl
