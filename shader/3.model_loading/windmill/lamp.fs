#version 330 core
in vec3 local;
out vec4 color;
uniform bool halo;
uniform bool enabled;

void main() {
    if (halo) {
        float r = length(local.xy);
        float glow = exp(-5.0 * r) * (1.0 - smoothstep(0.65, 1.0, r));
        color = vec4(vec3(1.0, 0.42, 0.08) * glow, 0.0);
    } else {
        vec3 glass = mix(vec3(1.0, 0.99, 0.77), vec3(1.0, 0.55, 0.12), abs(local.y) * 1.8);
        color = vec4(enabled ? glass : vec3(0.21, 0.17, 0.16), 1.0);
    }
}
