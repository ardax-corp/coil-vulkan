#version 450

layout(push_constant) uniform PC {
    vec4 color;
} pc;

layout(location = 0) out vec4 v_color;

vec2 positions[3] = vec2[](
    vec2(-1.0, -1.0),
    vec2(3.0, -1.0),
    vec2(-1.0, 3.0)
);

void main() {
    gl_Position = vec4(positions[gl_VertexIndex], 0.0, 1.0);
    v_color = pc.color;
}
