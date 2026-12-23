// Liga o SMAA 1x (src/third_party/smaa, MIT) aos nomes do GLSL.
#define SMAA_CUSTOM_SL
#define SMAA_RT_METRICS F.size.zwxy
#define SMAA_THRESHOLD 0.07
#define SMAA_MAX_SEARCH_STEPS 24
#define SMAA_MAX_SEARCH_STEPS_DIAG 12
#define SMAA_CORNER_ROUNDING 25
#define SMAATexture2D(tex) sampler2D tex
#define SMAATexturePass2D(tex) tex
#define SMAASampleLevelZero(tex, coord) textureLod(tex, coord, 0.0)
#define SMAASampleLevelZeroPoint(tex, coord) textureLod(tex, coord, 0.0)
#define SMAASampleLevelZeroOffset(tex, coord, offset) textureLodOffset(tex, coord, 0.0, offset)
#define SMAASample(tex, coord) textureLod(tex, coord, 0.0)
#ifndef SMAASamplePoint
#define SMAASamplePoint(tex, coord) textureLod(tex, coord, 0.0)
#endif
#define SMAASampleOffset(tex, coord, offset) textureLodOffset(tex, coord, 0.0, offset)
#define SMAA_FLATTEN
#define SMAA_BRANCH
#define lerp(a, b, t) mix(a, b, t)
#define saturate(a) clamp(a, 0.0, 1.0)
#define mad(a, b, c) (a * b + c)
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define int2 ivec2
#define int3 ivec3
#define int4 ivec4
#define bool2 bvec2
#define bool4 bvec4
#include "SMAA.hlsl"
