#pragma once

#include "gl_model.hpp"
#include <filesystem>

namespace tutorial::gl {

// 需要当前线程已有 OpenGL 上下文。文件或场景不可用时抛出 std::runtime_error。
class ModelLoader {
public:
    [[nodiscard]] static Model load(const std::filesystem::path& file);
};

} // namespace tutorial::gl
