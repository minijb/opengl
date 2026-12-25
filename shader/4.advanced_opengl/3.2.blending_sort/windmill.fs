#version 330 core
in vec2 TexCoords;
out vec4 FragColor;
uniform vec3 tint;
uniform float opacity;
uniform bool cutout;

// 在 UV 上生成一扇拱窗的 RGBA。也可以换成 texture(texture1, TexCoords)。
vec4 windowColor(vec2 uv)
{
    vec2 p = (uv - 0.5) * vec2(2.0, 2.6);
    vec2 arch = vec2(p.x, max(p.y - 0.3, 0.0));
    float edge = min(1.0 - length(arch), p.y + 1.3);
    if (edge < 0.0) return vec4(0.055, 0.09, 0.16, 0.0); // 拱顶外完全透明

    // 不透明的铜框、窗棂和拱顶花纹。
    vec3 brass = vec3(0.97, 0.75, 0.42);
    vec3 wood = vec3(0.24, 0.12, 0.12);
    float bars = min(abs(p.y - 0.3), abs(abs(p.x) - 0.48));
    float diamond = abs(abs(p.x) + abs(p.y + 0.48) - 0.46);
    if (p.y > 0.3) {
        bars = min(abs(arch.y - abs(arch.x)), abs(length(arch) - 0.37));
        diamond = 1.0;
    }
    if (edge < 0.075) return vec4(edge > 0.045 ? brass : wood, 1.0);
    if (bars < 0.018 || diamond < 0.016) return vec4(brass, 1.0);

    // 玻璃用直通 Alpha，RGB 没有预先乘以透明度。
    return vec4(tint, opacity);
}

void main()
{
    vec4 pane = windowColor(TexCoords);
    if (cutout && pane.a < 0.1)
        discard;
    FragColor = pane;
}
