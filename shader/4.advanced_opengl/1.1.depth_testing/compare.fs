#version 330 core
in vec2 TexCoords;
out vec4 FragColor;

uniform vec3 color;
uniform int mode;  // 0: color, 1: window depth, 2: linear depth
uniform float nearPlane;
uniform float farPlane;

void main()
{
    if (mode == 0) {
        // Outline each card so that the occluded edges are easy to spot.
        vec2 edge = min(TexCoords, 1.0 - TexCoords);
        float border = 1.0 - smoothstep(0.008, 0.012, min(edge.x, edge.y));
        FragColor = vec4(mix(color, vec3(1.0), border * 0.65), 1.0);
        return;
    }

    // gl_FragCoord.z belongs to this fragment. Only change its color for display.
    float depth = gl_FragCoord.z;
    if (mode == 2) {
        float zNdc = depth * 2.0 - 1.0;
        float distanceZ = (2.0 * nearPlane * farPlane)
                        / (farPlane + nearPlane - zNdc * (farPlane - nearPlane));
        depth = distanceZ / farPlane;
    }
    FragColor = vec4(vec3(depth), 1.0);
}
