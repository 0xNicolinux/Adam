// Quem segue ossos, já na pose, para os raios: cada ponto pintado é um vértice, guardado na memória da placa.
#include "render/shaders/scene.slang"

struct Push {
    Vertex* vertices;
    Bone* bones;
    Hold* holds;
    Vertex* posed;
    uint first;    // os ossos dele, contando de 1
    uint corners;  // quantos vértices
    uint row;      // a primeira fileira dele na passada
    uint across;   // pontos por fileira
};
[[vk::push_constant]] Push push;

[shader("vertex")]
float4 poseVertex(uint vertex : SV_VulkanVertexID) : SV_Position {
    return float4(float2((vertex << 1) & 2, vertex & 2) * 2 - 1, 0, 1);
}

[shader("fragment")]
void poseFragment(float4 position : SV_Position) {
    const uint2 cell = uint2(position.xy);
    const uint vertex = (cell.y - push.row) * push.across + cell.x;
    if (vertex >= push.corners) return;
    Vertex v = push.vertices[vertex];
    const Bone bone = boneAt(push.bones, push.holds, push.first, vertex);
    v.at = bent(bone, v.at, 1);
    v.normal = normalize(bent(bone, v.normal, 0));
    push.posed[vertex] = v;
}
