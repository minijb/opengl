#version 330 core
out vec4 FragColor;
uniform vec3 color;

void main()
{
    // 哪些位置允许上色，由 OpenGL 的模板测试决定。
    FragColor = vec4(color, 1.0);
}
