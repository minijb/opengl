#version 330 core
in vec2 TexCoords;
out vec4 FragColor;
uniform sampler2D screenTexture;
uniform int effect; // 0 原色，1 灰度，2 Sobel 边缘

float gray(vec2 uv)
{
    return dot(texture(screenTexture, uv).rgb, vec3(0.2126, 0.7152, 0.0722));
}

void main()
{
    vec2 uv = TexCoords;
    vec3 result = texture(screenTexture, uv).rgb;
    if (effect == 1) {
        result = vec3(gray(uv));
    } else if (effect == 2) {
        // 在纹理上平移一个像素，窗口大小改变后仍然成立。
        vec2 stepUV = 1.0 / vec2(textureSize(screenTexture, 0));
        vec2 x = vec2(stepUV.x, 0.0);
        vec2 y = vec2(0.0, stepUV.y);
        float tl = gray(uv - x + y), tr = gray(uv + x + y);
        float bl = gray(uv - x - y), br = gray(uv + x - y);
        float gx = tr + 2.0 * gray(uv + x) + br - tl - 2.0 * gray(uv - x) - bl;
        float gy = tl + 2.0 * gray(uv + y) + tr - bl - 2.0 * gray(uv - y) - br;
        result = vec3(length(vec2(gx, gy)));
    }
    FragColor = vec4(result, 1.0);
}
