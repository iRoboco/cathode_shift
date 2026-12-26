#version 310 es
precision highp float;

// =============================================================================
//  glow_add.frag — v3: ТОНКИЙ пульсирующий контур прицела.
//  Маска — залитый силуэт куба: внутри m ≈ 1, снаружи m ≈ 0, переходная
//  полоса (размытый край) — тонкое кольцо. Полосовой фильтр
//  s(low) - s(high) выделяет ТОЛЬКО край, без заливки грани.
//  Яркость модулируется синусом от u_time (пульсация).
// =============================================================================

layout(location = TEXCOORD0) in vec2 v_texCoord;

layout(binding = 0) uniform sampler2D u_texture;

layout(std140) uniform fs_ub {
    vec4  u_color;
    float u_time;    // секунды, кадровый аккумулятор (SelectionGlowNode::update)
    float u_pad0;
    float u_pad1;
    float u_pad2;
};

layout(location = SV_Target0) out vec4 FragColor;

void main(void)
{
    float m = texture(u_texture, v_texCoord).r;

    // Полоса перехода: рампы близки друг к другу — чем ближе, тем
    // тоньше линия (0.35/0.75 толще, 0.55/0.62 тоньше).
    float inner = smoothstep(0.45, 0.58, m);
    float outer = smoothstep(0.62, 0.92, m);
    float edge  = clamp(inner - outer, 0.0, 1.0);

    // Пульсация: 0.55..1.0, ~3 цикла/сек. Скорость — множитель у u_time.
    float pulse = 0.55 + 0.45 * sin(u_time * 3.0);

    FragColor = vec4(u_color.rgb * edge * pulse * 1.7, 1.0);
}
