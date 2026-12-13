#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace tutorial::gl {

struct Transform {
    glm::vec3 position{0.0f};
    glm::vec3 rotationDegrees{0.0f};
    glm::vec3 scale{1.0f};

    [[nodiscard]] glm::mat4 modelMatrix() const {
        const auto radians = glm::radians(rotationDegrees);
        auto model = glm::translate(glm::mat4(1.0f), position);
        model = glm::rotate(model, radians.x, glm::vec3(1, 0, 0));
        model = glm::rotate(model, radians.y, glm::vec3(0, 1, 0));
        model = glm::rotate(model, radians.z, glm::vec3(0, 0, 1));
        return glm::scale(model, scale);
    }
};

} // namespace tutorial::gl
