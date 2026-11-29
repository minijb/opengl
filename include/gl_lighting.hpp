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
// 为什么是普通 struct(而不是 class / map / vector):
//   * 字段固定、编译期已知 → struct 聚合类型, 零开销、可整体传参;
//   * 字段名与 GLSL 成员一一对应 → setter 是机械的 "light." + 字段名;
//   * 可扩展: 第 5 章点光/聚光要加 direction/cutOff/attenuation, 第 6 章多光源复用。
//
// ⚠ 边界(将来 UBO): 这里走"每个字段单独 setVec3/setFloat"的经典路径, 不依赖
//   内存布局。将来若换 layout(std140) + UBO 整块上传, vec3 的基础对齐是 16 字节
//   而非 12, 这个裸 struct 不能直接 memcpy, 需要另建 std140 对齐版本。
// ============================================================================

#include "gl_program.hpp"

#include <glm/glm.hpp>

namespace tutorial::gl {

// 材质: 表面对三类光的反射能力。默认值 = 教程 3.1 的珊瑚橙材质。
struct Material {
    glm::vec3 ambient   = glm::vec3(1.0f, 0.5f, 0.31f);  // 环境光反射率(常取 = diffuse)
    glm::vec3 diffuse   = glm::vec3(1.0f, 0.5f, 0.31f);  // 漫反射反射率(物体"本色")
    glm::vec3 specular  = glm::vec3(0.5f, 0.5f, 0.5f);   // 镜面高光颜色(常为白/灰)
    float     shininess = 32.0f;                          // 高光锐度(2^n 档: 2/4/.../256)
};

// 光源: 位置 + 三种强度的颜色。默认值 = 教程 3.1 的白光。
struct Light {
    glm::vec3 position = glm::vec3(1.2f, 1.0f, 2.0f);   // 世界坐标位置(点光)
    glm::vec3 ambient  = glm::vec3(0.2f, 0.2f, 0.2f);   // 环境光强度(弱)
    glm::vec3 diffuse  = glm::vec3(0.5f, 0.5f, 0.5f);   // 漫反射强度(主色)
    glm::vec3 specular = glm::vec3(1.0f, 1.0f, 1.0f);   // 镜面强度(常为满强度)

    // 从一个"基础色"派生三种强度(LearnOpenGL 1.colors 的经典比例):
    //   ambient  = 主色 × 0.2(环境光弱化)
    //   diffuse  = 主色 × 0.5(灯的实际颜色)
    //   specular = 白(高光不被染色, 保持中性)
    // setColor(白色) 恰好还原上面的默认值 (0.2, 0.5, 1.0)。
    void setColor(const glm::vec3& color) {
        ambient  = color * 0.2f;
        diffuse  = color * 0.5f;
        specular = glm::vec3(1.0f);
    }
};

// 把整个 struct 摊开成 uniform。注意名字带前缀:
//   setLight 里的 "light.position" 对应 shader 里 struct Light 的 position 成员。
inline void setMaterial(const Program& program, const Material& m) {
    program.setVec3("material.ambient",    m.ambient);
    program.setVec3("material.diffuse",    m.diffuse);
    program.setVec3("material.specular",   m.specular);
    program.setFloat("material.shininess", m.shininess);
}

inline void setLight(const Program& program, const Light& l) {
    program.setVec3("light.position", l.position);
    program.setVec3("light.ambient",  l.ambient);
    program.setVec3("light.diffuse",  l.diffuse);
    program.setVec3("light.specular", l.specular);
}

} // namespace tutorial::gl
