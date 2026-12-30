// Um traço escuro onde a distância muda de repente. dials.x: grossura, em pontos; dialTint: a cor.
float3 screen(View view) {
    const float2 step = view.dials.x / view.size;
    const float here = view.ahead(view.uv);
    float jump = 0;
    for (int i = 0; i < 8; ++i) {
        const float turn = i * 0.7854;
        jump = max(jump, view.ahead(view.uv + float2(cos(turn), sin(turn)) * step) / here - 1);
    }
    return lerp(view.color(view.uv), view.dialTint, smoothstep(0.06, 0.12, jump));
}
