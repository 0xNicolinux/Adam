#pragma once

namespace adam {

// O RmlUi não dá estilo a nada: sem isto, até um div fica no meio da linha. Vale para todo documento, e tudo
// pode ser trocado por ele. Só há o comportamento e as medidas; a aparência é do jogo.
inline constexpr const char* baseStyle = R"(
body { width: 100%; height: 100%; nav: auto; }
div, p, h1, h2, h3, h4, header, footer, main, section, nav, ul, li, form, hr { display: block; }
strong, b { font-weight: bold; }
em, i { font-style: italic; }
table { display: table; box-sizing: border-box; }
tr { display: table-row; }
td, th { display: table-cell; box-sizing: border-box; }
col { display: table-column; }
colgroup { display: table-column-group; }
thead, tbody, tfoot { display: table-row-group; }

button, input, select { display: inline-block; tab-index: auto; focus: auto; nav: auto; box-sizing: border-box; }
button { text-align: center; }
select { text-align: left; }
input.range { nav-left: none; nav-right: none; width: 12em; height: 1.2em; }
input.range slidertrack { height: 100%; }
input.range sliderbar { width: 1.2em; height: 100%; }
input.range sliderarrowdec, input.range sliderarrowinc { width: 0; height: 0; }
input.text, input.password { width: 14em; cursor: text; }
input.checkbox, input.radio { width: 1.2em; height: 1.2em; }

scrollbarvertical { width: 8dp; }
scrollbarhorizontal { height: 8dp; }
scrollbarvertical sliderbar { width: 100%; min-height: 24dp; background-color: #8888; }
scrollbarhorizontal sliderbar { height: 100%; min-width: 24dp; background-color: #8888; }
scrollbarvertical sliderarrowdec, scrollbarvertical sliderarrowinc,
scrollbarhorizontal sliderarrowdec, scrollbarhorizontal sliderarrowinc { width: 0; height: 0; }
)";

}  // namespace adam
