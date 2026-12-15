#pragma once

#include <glm/glm.hpp>
#include <type_traits>

namespace tutorial::gl {

// 与 1.cast_spot_light.vs 的 location 0、1、2 对应。
struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 texCoords;
};

static_assert(std::is_standard_layout_v<Vertex>); // 允许用 offsetof 取得真实偏移

} // namespace tutorial::gl
