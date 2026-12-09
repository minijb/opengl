#pragma once

// ============================================================================
// Camera —— FPS/飞行相机(方案 A:LearnOpenGL 官方 camera.h 的 Euler 角 + lookAt)
//
// 把散落在 main.cpp 里的相机状态(cameraPos / cameraFront / cameraUp /
// yaw / pitch / fov)收进一个对象, 输入回调只负责"喂增量", 相机自己
// 维护朝向基向量与视角矩阵。
//
// ── RAII 在这里的含义 ────────────────────────────────────────────────
// 相机不持有 GL 对象(没有 id 要 delete), 所以不需要析构函数。
// 本类的 RAII 体现在【构造即获得完整、可用的状态】:
//   * 所有成员在初始化列表里一次到位, 无半配置状态;
//   * 构造体末尾调用 updateVectors() 把 Front/Right/Up 三个基向量算好 ——
//     于是"构造完成"和"可直接 GetViewMatrix / processKeyboard"是同一个时刻;
//   * 没有两段式 init():外界不可能拿到一个"还没算好基向量"的相机。
// 换句话说, 相机拥有的"资源"是它的几何不变量(基向量正交、pitch 有界),
// 所有会破坏不变量的修改都收在 process*/set* 里, 成员对外只读。
//
// 与 LearnOpenGL 官方实现的差异(仅命名/风格, 语义一致):
//   * snake_case 成员 + 尾下划线, 方法 camelCase —— 对齐本项目 gl_*.hpp;
//   * 成员私有 + 只读 getter, 而非公开字段;
//   * Zoom 改叫 fov(与现有 main.cpp 的变量名一致)。
// ============================================================================

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>   // glm::lookAt

#include <cmath>                           // std::cos / std::sin

namespace tutorial::gl {

// 移动方向:把"窗口系统的按键"与"相机自身的移动语义"解耦。
// 回调里 GLFW_KEY_W → Forward, 相机只管 Forward 该往哪走。
enum class CameraMovement {
    Forward,
    Backward,
    Left,
    Right,
};

class Camera {
public:
    // 默认参数(= LearnOpenGL 默认值, 也等于原 main.cpp 里的初值)
    static constexpr float kDefaultYaw         = -90.0f;
    static constexpr float kDefaultPitch       =   0.0f;
    static constexpr float kDefaultSpeed       =   2.5f;
    static constexpr float kDefaultSensitivity =   0.1f;
    static constexpr float kDefaultFov         =  45.0f;
    static constexpr float kMinFov             =   1.0f;
    static constexpr float kPitchLimit         =  89.0f;

    // 构造即完整:初始化列表填满全部状态, 函数体末尾 updateVectors()
    // 把 Front/Right/Up 算出来 —— 对象一出构造就是"可直接用"的相机。
    Camera(glm::vec3 position = glm::vec3(0.0f, 0.0f, 0.0f),
           glm::vec3 worldUp  = glm::vec3(0.0f, 1.0f, 0.0f),
           float yaw = kDefaultYaw, float pitch = kDefaultPitch)
        : position_(position)
        , worldUp_(glm::normalize(worldUp))
        , yaw_(yaw)
        , pitch_(pitch)
        , movementSpeed_(kDefaultSpeed)
        , mouseSensitivity_(kDefaultSensitivity)
        , fov_(kDefaultFov) {
        updateVectors();
    }

    // ---- 视角矩阵 -----------------------------------------------------------
    [[nodiscard]] glm::mat4 viewMatrix() const {
        return glm::lookAt(position_, position_ + front_, up_);
    }

    // ---- 输入处理(输入回调只喂增量, 不直接碰相机内部状态)------------------

    // 键盘移动。dt 用于帧率无关的匀速移动(velocity = speed · dt)。
    void processKeyboard(CameraMovement direction, float deltaTime) {
        const float velocity = movementSpeed_ * deltaTime;
        switch (direction) {
        case CameraMovement::Forward:  position_ += front_ * velocity; break;
        case CameraMovement::Backward: position_ -= front_ * velocity; break;
        case CameraMovement::Left:     position_ -= right_ * velocity; break;
        case CameraMovement::Right:    position_ += right_ * velocity; break;
        }
    }

    // 鼠标视角。constrainPitch 钳制 pitch 到 ±89° 防止画面翻转。
    void processMouseMovement(float xoffset, float yoffset, bool constrainPitch = true) {
        xoffset *= mouseSensitivity_;
        yoffset *= mouseSensitivity_;
        yaw_   += xoffset;
        pitch_ += yoffset;

        if (constrainPitch) {
            if (pitch_ >  kPitchLimit) pitch_ =  kPitchLimit;
            if (pitch_ < -kPitchLimit) pitch_ = -kPitchLimit;
        }
        updateVectors();   // 朝向变了, 基向量必须重算, 否则 view 矩阵用旧方向
    }

    // 滚轮缩放 = 改 fov(透视投影的开角)。
    void processMouseScroll(float yoffset) {
        fov_ -= yoffset;
        if (fov_ <  kMinFov)     fov_ =  kMinFov;
        if (fov_ >  kDefaultFov) fov_ =  kDefaultFov;
    }

    // ---- 只读 getter(返回引用避免拷贝; 外界要"读"但没资格"写")-------------
    [[nodiscard]] const glm::vec3& position()  const { return position_; }
    [[nodiscard]] const glm::vec3& front()     const { return front_; }
    [[nodiscard]] const glm::vec3& up()        const { return up_; }
    [[nodiscard]] const glm::vec3& right()     const { return right_; }
    [[nodiscard]] const glm::vec3& worldUp()   const { return worldUp_; }
    [[nodiscard]] float yaw()            const { return yaw_; }
    [[nodiscard]] float pitch()          const { return pitch_; }
    [[nodiscard]] float fov()            const { return fov_; }
    [[nodiscard]] float movementSpeed()  const { return movementSpeed_; }
    [[nodiscard]] float mouseSensitivity() const { return mouseSensitivity_; }

    // ---- 显式 setter(只有真正需要的才开放)----------------------------------
    void setPosition(const glm::vec3& p) { position_ = p; }
    void setMovementSpeed(float speed)   { movementSpeed_ = speed; }
    void setMouseSensitivity(float sens) { mouseSensitivity_ = sens; }
    void setFov(float fov)               { fov_ = fov; }

private:
    // 由 yaw/pitch 重算 Front/Right/Up 三个正交基向量。
    // 这是唯一会改基向量的地方, 被构造体与 processMouseMovement 调用。
    void updateVectors() {
        glm::vec3 front;
        front.x = std::cos(glm::radians(yaw_)) * std::cos(glm::radians(pitch_));
        front.y = std::sin(glm::radians(pitch_));
        front.z = std::sin(glm::radians(yaw_)) * std::cos(glm::radians(pitch_));
        front_ = glm::normalize(front);
        right_ = glm::normalize(glm::cross(front_, worldUp_));
        up_    = glm::normalize(glm::cross(right_, front_));
    }

    glm::vec3 position_;
    glm::vec3 front_;
    glm::vec3 up_;
    glm::vec3 right_;
    glm::vec3 worldUp_;

    float yaw_;
    float pitch_;

    float movementSpeed_;
    float mouseSensitivity_;
    float fov_;
};

} // namespace tutorial::gl
