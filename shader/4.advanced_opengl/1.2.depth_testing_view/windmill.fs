#version 330 core
out vec4 FragColor;
uniform float nearPlane;
uniform float farPlane;
uniform bool linearize;

void main()
{
    float depth = gl_FragCoord.z;
    if (linearize) {
        // 还原观察空间中沿 -Z 轴的距离。裁剪面必须与 glm::perspective 一致。
        float z = depth * 2.0 - 1.0;
        float distanceZ = (2.0 * nearPlane * farPlane)
                        / (farPlane + nearPlane - z * (farPlane - nearPlane));
        // 初始相机距风车约 10 个单位。只放大显示对比度，不改深度测试。
        depth = clamp(distanceZ / 16.0, 0.0, 1.0);
    }
    FragColor = vec4(vec3(depth), 1.0);
}
