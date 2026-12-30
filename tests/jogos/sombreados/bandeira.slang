#include "ventos.slang"

// O pano balança mais longe do mastro, que fica em x = -0,5 do modelo. dials.x: força.
void bend(inout float3 at, inout float3 normal, Spot spot) {
    const float loose = (spot.local.x + 0.5) * spot.dials.x;
    const float here = gust(at, spot.time);
    normal = normalize(normal - float3(gust(at + float3(0.02, 0, 0), spot.time) - here, 0, 0) * loose * 50);
    at.z += here * loose;
}

void surface(inout Paint paint, Spot spot) {
    const float stripe = step(0.5, frac(spot.uv.y * 2.5));
    paint.color = lerp(paint.color, spot.dialTint, stripe);
}
