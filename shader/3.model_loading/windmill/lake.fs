#version 330 core
in vec3 ray;
in vec2 uv;
out vec4 color;
uniform vec3 eye;
uniform float waterLevel;
uniform float time;
uniform sampler2D reflection;

const vec3 sunDirection = vec3(-0.082, 0.118, -1.0);

// 把前后两个半球映射到同一段山脊，绕岛转身时避免在 ±π 产生接缝。
float horizonX(vec3 d) {
    return atan(d.x, max(abs(d.z), 0.00001));
}

float hash(vec2 p) {
    vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x),
               mix(hash(i + vec2(0, 1)), hash(i + 1.0), f.x), f.y);
}

// 远处的山脊用折线组成，近处加一层针叶林剪影。
float ridge(float x, float seed) {
    return mix(hash(vec2(floor(x), seed)), hash(vec2(floor(x) + 1.0, seed)), fract(x));
}

vec3 landscape(vec3 d) {
    float distanceToSun = length(d - normalize(sunDirection));
    float h = d.y;
    float x = horizonX(d);
    vec3 sky = mix(vec3(1.0, 0.60, 0.40), vec3(0.72, 0.37, 0.55), smoothstep(0.0, 0.14, h));
    sky = mix(sky, vec3(0.105, 0.13, 0.34), smoothstep(0.075, 0.285, h));
    sky += vec3(0.45, 0.31, 0.08) * exp(-5.0 * distanceToSun);
    sky += vec3(0.24, 0.32, 0.17) * exp(-22.0 * distanceToSun);
    sky = mix(sky, vec3(1.0, 0.96, 0.76), 1.0 - smoothstep(0.047, 0.0485, distanceToSun));

    vec2 cell = vec2(x, h) * 92.0;
    float star = hash(floor(cell));
    float radius = length(fract(cell) - vec2(0.2 + star * 0.6, 0.5));
    sky += step(0.964, star) * (1.0 - smoothstep(0.015, 0.105, radius))
         * smoothstep(0.12, 0.25, h) * 0.8;

    vec2 c = vec2(x * 7.0 + time * 0.012, h * 80.0);
    float clouds = noise(c) + 0.36 * noise(c * 2.0);
    sky = mix(sky, vec3(1.0, 0.68, 0.62), 0.44 * smoothstep(0.83, 1.08, clouds)
              * (1.0 - smoothstep(0.08, 0.23, h)));

    float farH = 0.013 + 0.088 * ridge(x * 9.0, 2.0) + 0.018 * ridge(x * 36.0, 3.0);
    float nearH = 0.002 + 0.044 * ridge(x * 13.0, 4.0) + 0.008 * ridge(x * 55.0, 5.0);
    float trees = 0.006 + 0.014 * ridge(x * 19.0, 6.0)
                + 0.018 * hash(vec2(floor(x * 175.0), 7.0)) * (1.0 - abs(fract(x * 175.0) * 2.0 - 1.0));
    sky = mix(sky, vec3(0.53, 0.34, 0.51), 1.0 - smoothstep(farH, farH + 0.001, h));
    sky = mix(sky, vec3(0.28, 0.24, 0.43), 1.0 - smoothstep(nearH, nearH + 0.001, h));
    sky = mix(sky, vec3(0.115, 0.15, 0.29), 1.0 - smoothstep(trees, trees + 0.001, h));
    return sky;
}

void main() {
    vec3 d = normalize(ray);
    if (d.y >= 0.0) {
        color = vec4(landscape(d), 1.0);
        return;
    }

    // 视线与湖面相交。用世界坐标采样两层移动的波纹，移动相机时波纹留在水面上。
    float t = (waterLevel - eye.y) / min(d.y, -0.001);
    vec2 p = eye.xz + d.xz * t;
    vec2 wave = p * vec2(2.0, 10.0);
    float swell = noise(wave * 0.43 + vec2(time * 0.31, -time * 0.75)) - 0.5;
    float ripple = noise(wave + vec2(-time * 0.48, time * 0.65)) - 0.5;
    // 远方一个像素会覆盖许多细波，逐渐换成按视角采样的低频水纹，避免闪烁。
    float nearby = 1.0 - smoothstep(10.0, 23.0, t);
    vec2 horizon = vec2(horizonX(d) * 36.0, d.y * 325.0);
    float distant = noise(horizon + vec2(time * 0.22, time * 0.8)) - 0.5;
    ripple = mix(distant, ripple, nearby);
    swell = mix(0.38 * distant, swell, nearby);
    float slope = (swell + ripple * 0.5) * smoothstep(0.0, 0.14, -d.y);
    vec3 reflectedRay = normalize(vec3(d.x + 0.03 * slope, abs(d.y - 0.14 * slope), d.z));
    vec3 sky = landscape(reflectedRay);
    vec3 lake = mix(sky, vec3(0.045, 0.20, 0.31), 0.20 + 0.70 * smoothstep(0.0, 0.49, -d.y));
    lake += vec3(0.07, 0.16, 0.18) * slope;
    float sunPath = max(0.0, dot(d.xz / max(length(d.xz), 0.00001), normalize(sunDirection.xz)));
    lake += vec3(1.0, 0.65, 0.32) * pow(sunPath, 360.0)
          * smoothstep(0.12, 0.42, ripple) * (1.0 - smoothstep(0.10, 0.36, -d.y));

    // 镜像画面在透明黑上绘制，alpha 表示实体覆盖率，RGB 还保留了灯光的光晕。
    vec2 offset = vec2(0.009 * ripple, 0.046 * slope);
    vec4 island = texture(reflection, uv + offset);
    lake = lake * (1.0 - 0.76 * island.a) + island.rgb * vec3(0.69, 0.70, 0.75);
    float glint = smoothstep(0.29, 0.46, ripple + swell * 0.3);
    lake += glint * vec3(0.12, 0.18, 0.21) * smoothstep(0.04, 0.35, -d.y);
    float shore = length(p) + 0.04 * ripple;
    lake += vec3(0.22, 0.52, 0.53) * (1.0 - smoothstep(0.0, 0.027, abs(shore - 1.94)))
          * smoothstep(-0.35, 0.21, swell);
    color = vec4(lake, 1.0);
}
