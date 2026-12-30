#pragma once
#include <array>
#include <string_view>

namespace adam {

// O que a abertura desenha, em texto. A maçã foi transcrita da marca da Adam, caractere por caractere.
struct ArtRow {
  int row = 0, column = 0;
  std::string_view text;
};

inline constexpr ArtRow leafArt[] = {
    {0, 7, R"(-------011001+-)"},
    {0, 70, R"(01)"},
    {1, 8, R"(01100101100011001)"},
    {1, 67, R"(00001)"},
    {2, 9, R"(010011101011111001)"},
    {2, 65, R"(0111111001)"},
    {3, 10, R"(111110011101011100)"},
    {3, 63, R"(110011111111)"},
    {4, 11, R"(011000001111111001)"},
    {4, 60, R"(0100111110001)"},
    {5, 12, R"(#00000##0110111000)"},
    {5, 57, R"(11100111000#)"},
    {6, 13, R"(##000011110111001)"},
    {6, 54, R"(11001111000-)"},
    {7, 15, R"(+0100111111100+)"},
    {7, 48, R"(+110100010111;+:)"},
    {8, 18, R"(;;=;;;;;=v+1%:)"},
    {8, 42, R"(++10001001111100011)"},
    {9, 30, R"(:00:=--=+11001010101000+==)"},
    {9, 57, R"(110)"},
    {10, 11, R"(+++;;;;)"},
    {10, 31, R"(-:01000000####======)"},
    {10, 57, R"(000)"},
    {11, 9, R"(-01100110011:----++#####========-1111:)"},
    {11, 57, R"(:1)"},
    {12, 7, R"(11010001011001000000====--)"},
    {12, 41, R"(000:')"},
    {12, 56, R"(0 :)"},
    {13, 5, R"(0111100101001011001)"},
    {13, 40, R"(00::)"},
    {13, 56, R"(0  0)"},
    {14, 4, R"(011111011111101110)"},
    {14, 39, R"(100:)"},
    {14, 59, R"(1)"},
    {15, 3, R"(110101111101111100)"},
    {15, 39, R"(011)"},
    {16, 2, R"(110011100111100000)"},
    {16, 38, R"(101)"},
    {17, 1, R"(+1011111111011001+)"},
    {17, 38, R"(00)"},
    {18, 1, R"(100001100011x++)"},
    {18, 37, R"(/01)"},
    {19, 0, R"(1++)"},
    {19, 37, R"(00:)"},
    {20, 0, R"(+)"},
    {20, 37, R"(00)"},
};

inline constexpr ArtRow bodyArt[] = {
    {20, 19, R"(001100011001--)"},
    {20, 43, R"(---0101001011001)"},
    {21, 16, R"(000111-######800100101011100001101100001101011)"},
    {22, 14, R"(0001kkvvvkkkvvkkxb%110111:011xkkkkkkkkkkkkkkkxkk01)"},
    {23, 12, R"(0001vvkvvvvkxkvvvvkzx#-;;;;+-++kvxvvvxkvvvvvxkxkkk001+)"},
    {24, 11, R"(Bmwblwvvvvvvvvvvvkkxxxk----------+kbddgdqqvwxxxxxkxxk001)"},
    {25, 10, R"(Bmwwdgpggqggqpbbvvxnxwkmmkkdpqqqpddbpdddddqquvkkvxxs010001)"},
    {26, 9, R"(bwwdddpppppowwxxxvxxxxnkdpgqqdaddgqqdabddddqvvkkkxvxxwxz0000)"},
    {27, 8, R"(Bmwqddpppxwvwxxxvvvxxxkkbbgqqqddqqqqqqpddddqdvvkvkxxse+0100001)"},
    {28, 7, R"(dqqddppdddqwwxnhdkkddgqqqqqqqddddddqqddbddddddqqwax-==0\\\\\)"},
    {29, 7, R"(hddgqqddddddqqdddbdgqqqpddqdpdddddddqqqqddwwqqppkba==00:/\\)"},
    {30, 6, R"(0seaddddddddqdddddddgqddddqqqqqddddddddgpdddxxee--===;\/\\\)"},
    {31, 6, R"(bddddqqdddddqqdqdqqqqqqqqqqqqqqqqqqdqwqqwqddawqm===-\//\\\)"},
    {32, 5, R"(coccooqdqqqqqqqddqqqqwwqwwwqqqqqqqwdqqwgdypbaoe-e=a=////\\)"},
    {33, 5, R"(cocoovdqddqqdddgqqpqdqqwwwwwwwwwqqwqdddsc=xu-====-o////\\\)"},
    {34, 5, R"(coccccqqqqqqqppdbpqqggdbbbwwqqdvvvvsoocccccc======+/\1111)"},
    {35, 5, R"(cccsqqqqddqwwwqqqpppdddba=aeececee=acaaaaa=ac====-+011001)"},
    {36, 5, R"(ccc=wqwwqqqqqwwwwwwqppdbb=ees==aeeaaaase========-+1000111)"},
    {37, 5, R"(occ=-ckddbbqdkdwkkkddkaacess-s-+scccec-osococo====:111011)"},
    {38, 5, R"(oc==-bbdpqqqqqqabbqpqdbscoe===-ooeooeeso-ooe==-====110010)"},
    {39, 5, R"(bdc=-bddddqqpggbddqdccwscccc:--oooeeac++=ssc-e-====1100001)"},
    {40, 5, R"(bdc===mmddkdopgggqqgggqpqqodde-ooocooqs=-owocx=-===0111010)"},
    {41, 5, R"(hddc===mddvwqpqgq&&qqqdpqqqqqdxvcoepwwd+wandsx:v-=-+0110001)"},
    {42, 6, R"(0dc===wqqqqddxxywyqqqwwqqwrik&&&bese++easc-;-c/;;;+=@000011)"},
    {43, 6, R"(bdq===ywqqq;;;;;;;;;;;;;dwwyvwzsseeaxxaas=s//;xx**+==+011000)"},
    {44, 7, R"(0qc===wwqqqv;;;;;;;;;;;vyxsssaas-sscs-sss-==;;++*++-+01011101)"},
    {45, 7, R"(odq====wqqqqx;;;;;;;;;;ossassscs-sososos:;;;;;;***++==+010110001)"},
    {46, 8, R"(bcc===wqqddxxxx;;;;;;/ssssssoso----osxs:;;;;;;*****++===0011000)"},
    {47, 8, R"(:occ===wqqqddxx;;;;;;;;occass+:=-soaos:;;;;;;***``*+====100010)"},
    {48, 9, R"(boc====qqdqdxx;;;;;;;;;:coass=-s:-sss-s;;;;;+````*=====11000)"},
    {49, 10, R"(0c=====wqqqdxx;;;xx++asass-::ococ--+--=;;++```++====+110000)"},
    {50, 10, R"(cccc===qwqqdvxxxxxxxkouzaxs:+mxcocc==+-+++````+`====111001)"},
    {51, 11, R"(aoco====xqqdx:+zzccznzxazas----=--+;``````````;====10000)"},
    {52, 12, R"(#qcc===yqpdxxblkaxxxzzzzas+-+:+```````````+;=====01000)"},
    {53, 13, R"(+oqcx==npqdxvcouazaaza--s+++++```````````*===+110000)"},
    {54, 14, R"(+occz==cvvzmmax---=====-aooo:;;:````````;s=+010000)"},
    {55, 15, R"(+doco==--znvxx========+=-oosc-==--=-+o:--+000000)"},
    {56, 17, R"(vccc===-c+==+=======+-coco---s===+s-==100000)"},
    {57, 18, R"(-voc===--===oesaaaaaboduces==c-cs:-==+ooo+)"},
    {58, 21, R"(+exonduvbooczne=--+-;z=*xoccceoqcqq-+)"},
    {59, 24, R"(=d=zpdx=+)"},
    {59, 44, R"(m=+zeeac=#)"},
};

// Os caracteres soltos em volta dela, em pixels da imagem de onde saíram.
struct ArtBit {
  float x = 0, y = 0;
  char letter = '0';
};
inline constexpr ArtBit bitArt[] = {
    {453, 125, 'E'}, {211, 153, '+'}, {606, 125, 'L'}, {560, 152, '0'}, {588, 166, '1'}, {632, 152, '0'},
    {676, 111, '0'}, {829, 84, '1'},  {803, 220, 'V'}, {491, 192, 'x'}, {230, 220, '0'}, {230, 233, '0'},
    {204, 233, 'B'}, {194, 247, '8'}, {606, 288, '2'}, {642, 302, '1'}, {677, 302, '1'}, {722, 328, '1'},
    {740, 328, '2'}, {776, 369, '2'}, {803, 396, 'Q'}, {221, 423, '0'}, {185, 464, 'R'}, {212, 464, 'V'},
    {167, 491, '0'}, {185, 518, '1'}, {803, 518, '1'}, {776, 545, '1'}, {757, 572, '1'}, {794, 572, '0'},
    {785, 600, '0'}, {776, 612, '0'}, {776, 640, '1'}, {803, 640, 'Y'}, {803, 655, '1'}, {829, 680, '1'},
    {177, 680, '0'}, {838, 750, '1'}, {212, 721, '0'}, {202, 735, 'V'}, {221, 762, '0'}, {230, 790, '1'},
    {239, 803, '0'}, {230, 816, '0'}, {830, 762, '0'}, {803, 790, '1'}, {803, 817, '0'}, {829, 790, '1'},
    {785, 843, '0'}, {803, 843, '1'}, {267, 857, '0'}, {285, 857, 'V'}, {757, 872, '1'}, {323, 898, '0'},
    {312, 911, '1'}, {730, 898, '1'},
};

// Quem fez as peças de que a Adam é feita. Toda ficha docs/decisoes/dep-*.md tem uma linha aqui:
// tests/abertura.py confere.
struct Thanks {
  std::string_view name;
  std::array<std::string_view, 2> does;  // em português e em inglês
};
inline constexpr Thanks thanks[] = {
    {"SDL", {"janela e controles", "window and input"}},
    {"Vulkan-Headers", {"conversa com a placa", "talking to the GPU"}},
    {"volk", {"carrega o Vulkan", "loads Vulkan"}},
    {"vk-bootstrap", {"prepara o Vulkan", "sets up Vulkan"}},
    {"Vulkan Memory Allocator", {"memória da placa", "GPU memory"}},
    {"Slang", {"shaders", "shaders"}},
    {"Luau", {"regras dos jogos", "game rules"}},
    {"Jolt Physics", {"física", "physics"}},
    {"RmlUi", {"telas e menus", "screens and menus"}},
    {"FreeType", {"letras das telas", "text on screen"}},
    {"miniaudio", {"som", "sound"}},
    {"meshoptimizer", {"modelos leves", "lighter models"}},
    {"bc7enc", {"texturas leves", "lighter textures"}},
    {"LodePNG", {"imagens", "images"}},
    {"nlohmann/json", {"dados", "data"}},
    {"openlibm", {"contas iguais em todo PC", "same math on every PC"}},
    {"doctest", {"testes", "tests"}},
    {"Lato", {"letra de reserva", "fallback font"}},
    {"JetBrains Mono", {"letra desta abertura", "this opening's font"}},
};

}  // namespace adam
