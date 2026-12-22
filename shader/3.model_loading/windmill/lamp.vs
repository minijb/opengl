#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 view;
uniform mat4 projection;
uniform vec3 center;
uniform bool halo;
out vec3 local;

void main() {
    local = aPos;
    // 灯罩使用世界坐标，光晕的四边形始终朝向相机。
    vec4 pos = view * vec4(center, 1.0);
    if (halo)
        pos.xyz += vec3(aPos.xy * 0.52, 0.13);
    else
        pos.xyz += mat3(view) * (aPos * vec3(0.15, 0.20, 0.15));
    gl_Position = projection * pos;
}
