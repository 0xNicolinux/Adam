// Pedra escura com veios que brilham e andam devagar.
void surface(inout Paint paint, Spot spot) {
    const float3 at = spot.local * 4 + float3(0, spot.time * 0.1, 0);
    const float vein = 1 - abs(spot.clouds(at) * 2 - 1);
    const float hot = pow(vein, 14);
    paint.color = lerp(paint.color, 0.02, hot);
    paint.gloss = 0.35;
    paint.glow = spot.dialTint * hot * (3 + spot.noise(at * 3 + spot.time));
}
