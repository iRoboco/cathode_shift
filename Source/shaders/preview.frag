#version 310 es
precision highp float;
layout(location = TEXCOORD0) in vec2 v_texCoord;
layout(binding = 0) uniform sampler2D u_tex0;
layout(std140) uniform fs_ub {
    vec4 u_tintColor;
};
layout(location = SV_Target0) out vec4 FragColor;
void main(void) {
    vec4 texel = texture(u_tex0, v_texCoord);
    FragColor = vec4(texel.rgb * mix(vec3(1.0), u_tintColor.rgb, 0.25), texel.a * u_tintColor.a);
}
