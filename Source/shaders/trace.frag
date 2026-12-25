#version 310 es
precision highp float;

layout(location = TEXCOORD0) in vec2 v_trace; // доля периметра и поперечная координата
layout(location = 1) in vec2 v_clock;         // обороты и секунды
layout(location = SV_Target0) out vec4 FragColor;

float random01(float x) {
    return fract(sin(x * 127.1 + 311.7) * 43758.5453);
}

void main(void) {
    float path = v_trace.x;
    float side = v_trace.y;
    float phase = fract(v_clock.x);
    float behind = fract(phase - path + 1.0);
    float along = min(behind, 1.0 - behind);
    float head = exp(-pow(along / 0.009, 2.0) - pow(abs(side) / 0.24, 2.0));
    // След быстро остывает по мере удаления от движущейся точки.
    float trail = exp(-behind * 12.0) * exp(-pow(abs(side) / 0.20, 2.0));
    float glow = exp(-along * 95.0) * exp(-abs(side) * 3.8) * 0.45;

    // Искры рождаются в дискретных точках контура и разлетаются поперёк ребра.
    float sparks = 0.0;
    float bin = floor(path * 96.0);
    for (int j = -4; j <= 4; ++j) {
        float k = mod(bin + float(j) + 96.0, 96.0);
        float spawn = (k + 0.5) / 96.0;
        float age = fract(phase - spawn + 1.0);
        float life = 0.045;
        if (age < life) {
            float seed = k + floor(v_clock.x - age) * 96.0;
            float t = age / life;
            float drift = (random01(seed + 3.0) * 2.0 - 1.0) * t;
            float travel = abs(fract(path - spawn + 0.5) - 0.5);
            float streak = exp(-pow(travel / (0.0015 + 0.001 * t), 2.0));
            sparks += streak * exp(-pow(abs(side - drift) / 0.10, 2.0)) * (1.0 - t);
        }
    }
    float alpha = clamp(head + trail + glow + sparks, 0.0, 1.0);
    vec3 cold = vec3(0.65, 0.10, 0.015);
    vec3 hot = vec3(1.0, 0.62, 0.12);
    vec3 color = mix(cold, hot, clamp(trail * 2.0 + sparks + glow, 0.0, 1.0));
    color = mix(color, vec3(1.0, 0.96, 0.78), clamp(head + sparks, 0.0, 1.0));
    FragColor = vec4(color, alpha);
}
