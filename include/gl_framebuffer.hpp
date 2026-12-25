#pragma once

#include <glad/glad.h>
#include <stdexcept>
#include <string>

namespace tutorial::gl {

// 单采样离屏目标。颜色需要在下一遍绘制中采样，深度和模板只供测试使用。
class Framebuffer {
public:
    Framebuffer() {
        glGenFramebuffers(1, &fbo_);
        glGenTextures(1, &color_);
        glGenRenderbuffers(1, &depthStencil_);
    }
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;
    ~Framebuffer() {
        glDeleteFramebuffers(1, &fbo_);
        glDeleteRenderbuffers(1, &depthStencil_);
        glDeleteTextures(1, &color_);
    }

    // 绑定目标并设置视口。首次绘制或尺寸改变时才分配附件存储。
    void bindForDrawing(int width, int height, bool withDepthStencil = true) {
        if (width <= 0 || height <= 0) throw std::invalid_argument("Invalid framebuffer size");
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glViewport(0, 0, width, height);
        const bool resized = width != width_ || height != height_;
        if (!resized && withDepthStencil == attached_) return;

        if (resized) {
            // ① 颜色附件。只分配第 0 级，不依赖 mipmap。
            GLint oldTexture = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
            glBindTexture(GL_TEXTURE_2D, color_);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_, 0);
            glBindTexture(GL_TEXTURE_2D, oldTexture);

            // ② 24 位深度与 8 位模板共用一个渲染缓冲对象（RBO）。
            glBindRenderbuffer(GL_RENDERBUFFER, depthStencil_);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
            glBindRenderbuffer(GL_RENDERBUFFER, 0);
        }
        // F4 传入 0 摘下附件。恢复其他模式时可以复用同一个 RBO。
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                  GL_RENDERBUFFER, withDepthStencil ? depthStencil_ : 0);
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Incomplete framebuffer, status " + std::to_string(status));
        width_ = width;
        height_ = height;
        attached_ = withDepthStencil;
    }

    // 切到其他绘制目标后，再读取这个颜色附件。
    void bindColor(GLuint unit) const {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, color_);
    }

private:
    GLuint fbo_ = 0, color_ = 0, depthStencil_ = 0;
    int width_ = 0, height_ = 0;
    bool attached_ = false;
};

} // namespace tutorial::gl
