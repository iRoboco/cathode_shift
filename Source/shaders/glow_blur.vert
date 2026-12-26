#version 310 es

// =============================================================================
//  glow_blur.vert — fullscreen-спрайт для проходов blur (H/V) в RenderTexture.
//  V-флип текстуры RT — как в highlight.vert (RenderTexture хранит текстуру
//  «вверх ногами» относительно спрайтового UV).
// =============================================================================

layout(location = POSITION)  in vec4 a_position;
layout(location = TEXCOORD0) in vec2 a_texCoord;

layout(location = TEXCOORD0) out vec2 v_texCoord;

layout(std140) uniform vs_ub {
    mat4  u_MVPMatrix;
    vec3  u_chunkOrigin;  // не используется
    float u_time;         // не используется
};

void main(void)
{
    v_texCoord  = vec2(a_texCoord.x, 1.0 - a_texCoord.y);
    gl_Position = u_MVPMatrix * vec4(a_position.xyz, 1.0);
}
