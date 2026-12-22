#version 330 core
layout (location = 0) in vec2 aPos;
uniform mat4 invViewProjection;
out vec3 ray;
out vec2 uv;

void main() {
    uv = aPos * 0.5 + 0.5;
    // 逆变换中已去掉相机平移，从屏幕坐标还原世界空间视线。
    ray = (invViewProjection * vec4(aPos, 1.0, 1.0)).xyz;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
