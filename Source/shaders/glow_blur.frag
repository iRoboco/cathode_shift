#version 310 es
precision highp float;

// =============================================================================
//  glow_blur.frag — separable Gaussian blur (линейное сэмплирование, 5 тапов).
//  u_blurDir.xy — смещение в текселях mask-RT (1.0 = 1 тексель ≈ 4 px экрана
//  при kRtScale = 0.25). H-проход: (r,0); V-проход: (0,r). Задаётся один раз
//  при создании спрайтов (SelectionGlowNode::rebuildTargets).
// =============================================================================

layout(location = TEXCOORD0) in vec2 v_texCoord;

layout(binding = 0) uniform sampler2D u_texture;

layout(std140) uniform fs_ub {
    vec4 u_blurDir;   // xy: направление, zw: резерв
};

layout(location = SV_Target0) out vec4 FragColor;

void main(void)
{
    vec2 d = u_blurDir.xy;
    vec3 c = texture(u_texture, v_texCoord).rgb * 0.2270270270;
    c += (texture(u_texture, v_texCoord + d * 1.3846153846).rgb +
          texture(u_texture, v_texCoord - d * 1.3846153846).rgb) * 0.3162162162;
    c += (texture(u_texture, v_texCoord + d * 3.2307692308).rgb +
          texture(u_texture, v_texCoord - d * 3.2307692308).rgb) * 0.0702702703;
    FragColor = vec4(c, 1.0);
}
