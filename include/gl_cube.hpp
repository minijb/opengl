#pragma once

// ============================================================================
// 立方体顶点数据(光照贴图版): 位置 vec3 + 法线 vec3 + UV vec2
//
// 用途: 2.lighting/4.x lighting_maps(漫反射贴图 container2.png / 镜面贴图
//       container2_specular.png)。与 2.1/3.x 那个"位置+法线"立方体的区别:
//       本版多了 UV 属性, 因为光照贴图需要在片段着色器里采样
//       texture(material.diffuse/specular, TexCoords)。
//
// 顶点布局(交错, 每顶点 8 个 float, 共 36 顶点 = 6 面 × 每面 6 顶点):
//   location 0: aPos       vec3 → 偏移 0
//   location 1: aNormal    vec3 → 偏移 3 * sizeof(float)
//   location 2: aTexCoords vec2 → 偏移 6 * sizeof(float)
//   stride = 8 * sizeof(float)
//
// 对应着色器里:
//   layout (location = 0) in vec3 aPos;
//   layout (location = 1) in vec3 aNormal;
//   layout (location = 2) in vec2 aTexCoords;
//
// 构造 Mesh(非索引, glDrawArrays 画 36 顶点):
//   const t::Mesh cube{cubeVertices, sizeof(cubeVertices), {
//       {0, 3, 8 * sizeof(float), 0},
//       {1, 3, 8 * sizeof(float), 3 * sizeof(float)},
//       {2, 2, 8 * sizeof(float), 6 * sizeof(float)},
//   }};
// ============================================================================

namespace tutorial::gl {

// 36 顶点, 每顶点 8 float(位置 + 法线 + UV)
inline constexpr float cubeVertices[] = {
    // 后面 (z = -0.5, 法线 -Z)
    -0.5f, -0.5f, -0.5f,   0.0f,  0.0f, -1.0f,   0.0f, 0.0f,
     0.5f,  0.5f, -0.5f,   0.0f,  0.0f, -1.0f,   1.0f, 1.0f,
     0.5f, -0.5f, -0.5f,   0.0f,  0.0f, -1.0f,   1.0f, 0.0f,
     0.5f,  0.5f, -0.5f,   0.0f,  0.0f, -1.0f,   1.0f, 1.0f,
    -0.5f, -0.5f, -0.5f,   0.0f,  0.0f, -1.0f,   0.0f, 0.0f,
    -0.5f,  0.5f, -0.5f,   0.0f,  0.0f, -1.0f,   0.0f, 1.0f,
    // 前面 (z = +0.5, 法线 +Z)
    -0.5f, -0.5f,  0.5f,   0.0f,  0.0f,  1.0f,   0.0f, 0.0f,
     0.5f, -0.5f,  0.5f,   0.0f,  0.0f,  1.0f,   1.0f, 0.0f,
     0.5f,  0.5f,  0.5f,   0.0f,  0.0f,  1.0f,   1.0f, 1.0f,
     0.5f,  0.5f,  0.5f,   0.0f,  0.0f,  1.0f,   1.0f, 1.0f,
    -0.5f,  0.5f,  0.5f,   0.0f,  0.0f,  1.0f,   0.0f, 1.0f,
    -0.5f, -0.5f,  0.5f,   0.0f,  0.0f,  1.0f,   0.0f, 0.0f,
    // 左面 (x = -0.5, 法线 -X)
    -0.5f,  0.5f,  0.5f,  -1.0f,  0.0f,  0.0f,   1.0f, 0.0f,
    -0.5f,  0.5f, -0.5f,  -1.0f,  0.0f,  0.0f,   1.0f, 1.0f,
    -0.5f, -0.5f, -0.5f,  -1.0f,  0.0f,  0.0f,   0.0f, 1.0f,
    -0.5f, -0.5f, -0.5f,  -1.0f,  0.0f,  0.0f,   0.0f, 1.0f,
    -0.5f, -0.5f,  0.5f,  -1.0f,  0.0f,  0.0f,   0.0f, 0.0f,
    -0.5f,  0.5f,  0.5f,  -1.0f,  0.0f,  0.0f,   1.0f, 0.0f,
    // 右面 (x = +0.5, 法线 +X)
     0.5f,  0.5f,  0.5f,   1.0f,  0.0f,  0.0f,   1.0f, 0.0f,
     0.5f, -0.5f, -0.5f,   1.0f,  0.0f,  0.0f,   0.0f, 1.0f,
     0.5f,  0.5f, -0.5f,   1.0f,  0.0f,  0.0f,   1.0f, 1.0f,
     0.5f, -0.5f, -0.5f,   1.0f,  0.0f,  0.0f,   0.0f, 1.0f,
     0.5f,  0.5f,  0.5f,   1.0f,  0.0f,  0.0f,   1.0f, 0.0f,
     0.5f, -0.5f,  0.5f,   1.0f,  0.0f,  0.0f,   0.0f, 0.0f,
    // 底面 (y = -0.5, 法线 -Y)
    -0.5f, -0.5f, -0.5f,   0.0f, -1.0f,  0.0f,   0.0f, 1.0f,
     0.5f, -0.5f, -0.5f,   0.0f, -1.0f,  0.0f,   1.0f, 1.0f,
     0.5f, -0.5f,  0.5f,   0.0f, -1.0f,  0.0f,   1.0f, 0.0f,
     0.5f, -0.5f,  0.5f,   0.0f, -1.0f,  0.0f,   1.0f, 0.0f,
    -0.5f, -0.5f,  0.5f,   0.0f, -1.0f,  0.0f,   0.0f, 0.0f,
    -0.5f, -0.5f, -0.5f,   0.0f, -1.0f,  0.0f,   0.0f, 1.0f,
    // 顶面 (y = +0.5, 法线 +Y)
    -0.5f,  0.5f, -0.5f,   0.0f,  1.0f,  0.0f,   0.0f, 1.0f,
     0.5f,  0.5f,  0.5f,   0.0f,  1.0f,  0.0f,   1.0f, 0.0f,
     0.5f,  0.5f, -0.5f,   0.0f,  1.0f,  0.0f,   1.0f, 1.0f,
     0.5f,  0.5f,  0.5f,   0.0f,  1.0f,  0.0f,   1.0f, 0.0f,
    -0.5f,  0.5f, -0.5f,   0.0f,  1.0f,  0.0f,   0.0f, 1.0f,
    -0.5f,  0.5f,  0.5f,   0.0f,  1.0f,  0.0f,   0.0f, 0.0f,
};

} // namespace tutorial::gl
