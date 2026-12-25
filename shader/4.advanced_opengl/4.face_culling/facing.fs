#version 330 core
in vec3 Normal;
out vec4 FragColor;

void main()
{
    // 正反面由投影后的顶点绕序决定。法线在这里只用于调节明暗。
    vec3 color = gl_FrontFacing ? vec3(0.12, 0.90, 0.88) : vec3(1.0, 0.38, 0.15);
    vec3 light = normalize(vec3(0.4, 0.8, 0.5));
    float shade = 0.42 + 0.58 * abs(dot(normalize(Normal), light));
    FragColor = vec4(color * shade, 1.0);
}
