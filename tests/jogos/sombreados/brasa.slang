// Some aos poucos, comido por ruído, com a borda em brasa. dials.x: de 0, inteiro, a 1, nada.
void surface(inout Paint paint, Spot spot) {
    const float left = spot.clouds(spot.local * 5) * 1.2 - spot.dials.x;
    paint.cover = left > 0 ? 1 : 0;
    paint.glow = spot.dialTint * (12 * smoothstep(0.07, 0, left));
}
