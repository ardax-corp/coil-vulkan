#version 450

layout(location = 0) out vec4 v_color;

vec2 positions[3] = vec2[](
    vec2(0.0, -0.55),
    vec2(0.55, 0.55),
    vec2(-0.55, 0.55)
);

vec4 colors[3] = vec4[](
    vec4(1.0, 0.2, 0.2, 1.0),
    vec4(0.2, 1.0, 0.3, 1.0),
    vec4(0.2, 0.4, 1.0, 1.0)
);

void main() {
    gl_Position = vec4(positions[gl_VertexIndex], 0.0, 1.0);
    v_color = colors[gl_VertexIndex];
}
