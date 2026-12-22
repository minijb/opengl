#pragma once

#include <glad/glad.h>
#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace tutorial {

// 在 swapBuffers 之前读出后缓冲。PPM 从顶行开始，OpenGL 的原点在左下角。
inline void saveSnapshot(const char* path, int width, int height) {
    std::vector<unsigned char> rgb(std::size_t(width) * height * 3);
    GLint alignment;
    glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
    std::ofstream file(path, std::ios::binary);
    file << "P6\n" << width << ' ' << height << "\n255\n";
    for (int y = height - 1; y >= 0; --y)
        file.write(reinterpret_cast<const char*>(rgb.data() + y * width * 3), width * 3);
    file.close();
    if (!file || glGetError() != GL_NO_ERROR) throw std::runtime_error("Snapshot failed");
}

} // namespace tutorial
