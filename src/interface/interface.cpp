#include "interface/interface.hpp"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/StyleSheetContainer.h>
#include <RmlUi/Core/StyleTypes.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Unit.h>
#include <RmlUi/Core/Variant.h>
#include <charconv>
#include <format>
#include <functional>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "estado/schema.hpp"
#include "estado/services.hpp"
#include "estado/texts.hpp"
#include "estado/world.hpp"
#include "interface/base_style.hpp"
#include "interface/model.hpp"
#include "interface/own.hpp"
#include "interface/painter.hpp"
#include "interface/services.hpp"
#include "render/overlay.hpp"
#include "render/renderer.hpp"

namespace adam {
namespace {

// Para o inspetor, as legendas e o jogo que ainda não escolheu a sua.
constexpr Rml::byte spareFont[] = {
#embed "LatoLatin-Regular.ttf"
};

constexpr const char* modelName = "game";

// O nome escrito em send('play') ou em 'waves' | text. Vazio se não for um texto.
std::string wordOf(const Rml::Variant& value) {
  return value.GetType() == Rml::Variant::STRING ? value.GetReference<Rml::String>() : "";
}

// O valor de um input chega sempre como texto: o de um deslizante é um número escrito.
bool isNumber(const std::string& text) {
  double number = 0;
  const auto read = std::from_chars(text.data(), text.data() + text.size(), number);
  return !text.empty() && read.ec == std::errc{} && read.ptr == text.data() + text.size();
}

bool isTextField(const Rml::Element& element) {
  if (element.GetTagName() == "textarea") return true;
  const auto type = element.GetAttribute<Rml::String>("type", "text");
  return element.GetTagName() == "input" && (type == "text" || type == "password");
}

struct Panel {
  EntityId id;
  std::string document;
  double layer = 0;
  bool grabs = false;
  Rml::ElementDocument* open = nullptr;
};

class Screens final : public Interface {
 public:
  Screens(const ReadAsset& read, Hands hands)
      : hands_(std::move(hands)), painter_(read), files_(read, desk_) {
    Rml::SetSystemInterface(&desk_);
    Rml::SetFileInterface(&files_);
    Rml::SetRenderInterface(&painter_);
    Rml::Initialise();
    Rml::LoadFontFace({spareFont, sizeof(spareFont)}, "adam", Rml::Style::FontStyle::Normal,
                      Rml::Style::FontWeight::Normal, true);
    base_ = Rml::Factory::InstanceStyleSheetString(baseStyle);
    context_ = Rml::CreateContext("adam", {1920, 1080});
    context_->GetRootElement()->SetProperty("font-family", "adam");
    own_ = std::make_unique<OwnScreens>(base_);
  }
  ~Screens() override {
    base_.reset();
    Rml::Shutdown();
  }
  Screens(const Screens&) = delete;
  Screens& operator=(const Screens&) = delete;

  Result<void> follow(const World& world) override {
    if (world.schema().hash() != schema_) rebuild(world.schema());
    desk_.tell((static_cast<double>(world.frame()) - 1) / 60);  // o caminho até este passo é de draw()
    model_->follow(world);
    letters_ = stateField<double>(world, "textSize");
    openPanels(world);
    findStills(world);
    findCaptions(world);
    handle_.DirtyAllVariables();
    context_->Update();
    findFocus();
    return outcome();
  }

  void prepare(const std::string& name) override { painter_.prepare(name); }

  Result<void> renew(const std::string& name) override {
    painter_.forget(name);
    if (name.ends_with(".png") || name.starts_with("kept:")) {
      Rml::ReleaseTexture(name);
      return outcome();
    }
    if (!files_.uses(name)) return {};
    Rml::Factory::ClearStyleSheetCache();
    Rml::Factory::ClearTemplateCache();
    reload();
    return outcome();
  }

  Result<void> speak(Texts texts) override {
    desk_.translator().speak(std::move(texts));
    reload();
    return outcome();
  }

  Result<const Overlay*> draw(Renderer& renderer, const World& world, Extent size, float part) override {
    if (!model_) {
      if (auto done = follow(world); !done) return std::unexpected(done.error());
    }
    desk_.tell((static_cast<double>(world.frame()) + part - 1) / 60);
    const Rml::Vector2i wanted(static_cast<int>(size.width), static_cast<int>(size.height));
    context_->SetDimensions(wanted);
    // 1dp é um ponto em uma tela de 1080 linhas. Uma tela estreita ainda precisa caber o que cabe em 4:3.
    const float ratio =
        std::min(static_cast<float>(size.height) / 1080, static_cast<float>(size.width) / 1440);
    context_->SetDensityIndependentPixelRatio(ratio);
    painter_.begin(renderer, size);
    context_->Update();
    context_->Render();
    own_->draw(size, ratio);
    overlay_ = painter_.finish();
    if (auto done = outcome(); !done) return std::unexpected(done.error());
    return &overlay_;
  }

  [[nodiscard]] bool waitsPicture() const override { return painter_.waitsStill(); }
  [[nodiscard]] std::vector<TakenStill> takeStills() override { return painter_.takeStills(); }
  void readStills(ReadAsset read) override { painter_.readStills(std::move(read)); }
  [[nodiscard]] std::uint64_t front() const override { return shown_ != nullptr ? changes_ : 0; }

  void press(MenuKey key) override {
    using namespace Rml::Input;
    constexpr std::array<KeyIdentifier, 5> keys = {KI_UP, KI_DOWN, KI_LEFT, KI_RIGHT, KI_RETURN};
    listens_ = true;
    context_->ProcessKeyDown(keys.at(static_cast<std::size_t>(key)), 0);
    context_->ProcessKeyUp(keys.at(static_cast<std::size_t>(key)), 0);
    listens_ = false;
  }

  void point(std::optional<std::array<float, 2>> at, bool pressed) override {
    listens_ = true;
    if (!at) {
      if (at_) context_->ProcessMouseLeave();
    } else {
      if (at != at_) {
        context_->ProcessMouseMove(static_cast<int>((*at)[0]), static_cast<int>((*at)[1]), 0);
        focusUnderPointer();
      }
      if (pressed && !pressed_) context_->ProcessMouseButtonDown(0, 0);
    }
    if (!pressed && pressed_) context_->ProcessMouseButtonUp(0, 0);
    at_ = at;
    pressed_ = pressed;
    listens_ = false;
  }

  void scroll(float notches) override {
    listens_ = true;
    context_->ProcessMouseWheel(-notches, 0);
    listens_ = false;
  }

  [[nodiscard]] bool writes() const override { return writesIn(*context_) || writesIn(own_->context()); }
  void type(const std::string& text) override {
    listens_ = true;
    writer().ProcessTextInput(text);
    listens_ = false;
  }
  void edit(const std::string& key) override {
    using namespace Rml::Input;
    constexpr std::array<std::pair<std::string_view, KeyIdentifier>, 6> keys = {{{"Backspace", KI_BACK},
                                                                                 {"Delete", KI_DELETE},
                                                                                 {"Left", KI_LEFT},
                                                                                 {"Right", KI_RIGHT},
                                                                                 {"Home", KI_HOME},
                                                                                 {"End", KI_END}}};
    const auto known = std::ranges::find(keys, key, &std::pair<std::string_view, KeyIdentifier>::first);
    if (known == keys.end()) return;
    listens_ = true;
    writer().ProcessKeyDown(known->second, 0);
    writer().ProcessKeyUp(known->second, 0);
    listens_ = false;
  }

  void measure(const std::string& text) override { own_->measure(text); }
  void inspect(const Inspected* seen) override { own_->inspect(seen); }
  bool touchInspector(std::optional<std::array<float, 2>> at, bool pressed, float wheel) override {
    return own_->touch(at, pressed, wheel);
  }
  [[nodiscard]] InspectorAsk askInspector() override { return own_->ask(); }

  [[nodiscard]] Actions take() override { return std::exchange(asked_, {}); }

 private:
  static bool writesIn(Rml::Context& context) {
    Rml::Element* const focus = context.GetFocusElement();
    return focus != nullptr && isTextField(*focus);
  }
  // O inspetor vem antes: quem clicou nele quer escrever nele.
  Rml::Context& writer() { return writesIn(own_->context()) ? own_->context() : *context_; }

  // O primeiro erro do que acabou de acontecer.
  Result<void> outcome() {
    auto mine = desk_.takeError();
    auto painted = painter_.takeError();
    if (mine) return std::unexpected(*std::move(mine));
    if (painted) return std::unexpected(*std::move(painted));
    return {};
  }

  // Abre de novo as telas, sem perder o lugar de quem navega.
  void reload() {
    for (Panel& panel : panels_) {
      const Rml::Element* const focus = panel.open != nullptr ? panel.open->GetFocusLeafNode() : nullptr;
      const std::string kept = focus != nullptr ? focus->GetId() : "";
      load(panel);
      Rml::Element* const same = panel.open != nullptr ? panel.open->GetElementById(kept) : nullptr;
      if (same != nullptr) same->Focus(true);
    }
  }

  // Os componentes são outros: tudo começa de novo.
  void rebuild(const Schema& schema) {
    context_->UnloadAllDocuments();
    context_->Update();
    panels_.clear();
    shown_ = nullptr;
    context_->RemoveDataModel(modelName);
    const bool first = !model_;
    model_ = std::make_unique<Model>();
    Rml::DataModelConstructor made = context_->CreateDataModel(modelName);
    model_->bind(made, schema);
    made.BindEventCallback("send",
                           [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& values) {
                             const Rml::Element* const from = event.GetTargetElement();
                             send(values, from != nullptr && isTextField(*from));
                           });
    if (first) addWriters(made);  // são do contexto, e não do modelo
    handle_ = made.GetModelHandle();
    schema_ = schema.hash();
  }

  // O que escreve em {{ }}: {{ points | number }}, {{ 'waves' | text(count) }} e {{ 'jump' | button }}.
  void addWriters(Rml::DataModelConstructor& to) {
    to.RegisterTransformFunc("number", [this](const Rml::VariantList& values) {
      const auto decimals = values.size() > 1 ? std::optional(values[1].Get<int>()) : std::nullopt;
      return Rml::Variant(desk_.translator().number(values.at(0).Get<double>(), decimals));
    });
    to.RegisterTransformFunc("text", [this](const Rml::VariantList& values) {
      const auto key = wordOf(values.at(0));
      if (key.empty()) return Rml::Variant(Rml::String());  // um campo de texto ainda vazio
      const auto found = desk_.translator().count(key, values.size() > 1 ? values[1].Get<double>() : 0);
      if (!found) desk_.fail({std::format("falta o texto {}", key), "texts"});
      return Rml::Variant(found.value_or(""));
    });
    to.RegisterTransformFunc("button", [this](const Rml::VariantList& values) {
      const auto action = wordOf(values.at(0));
      if (action.empty()) return Rml::Variant(Rml::String());  // um campo ainda vazio, como em text
      const auto found = hands_.button(action);
      if (!found) desk_.fail({std::format("controls.luau não tem a ação {}", action)});
      // O nome de uma tecla pode ter tradução: ["key.Space"] = "Espaço".
      return Rml::Variant(
          desk_.translator().count("key." + found.value_or(""), 0).value_or(found.value_or("")));
    });
  }

  // Só o que a pessoa faz vira ação: um valor que mudou por conta das regras não volta para elas.
  // written: veio de um campo de texto, em que "10" é o que se escreveu, e não um número.
  void send(const Rml::VariantList& values, bool written) {
    if (values.empty() || values.size() > 2 || wordOf(values[0]).empty()) {
      desk_.fail({"send recebe o nome da ação e, se quiser, um número"});
      return;
    }
    if (!listens_) return;
    std::variant<bool, double, std::string>& to = asked_[wordOf(values[0])];
    if (values.size() == 1) {
      to = true;
    } else if (values[1].GetType() == Rml::Variant::BOOL) {
      to = values[1].Get<bool>();
    } else if (values[1].GetType() == Rml::Variant::STRING && (written || !isNumber(wordOf(values[1])))) {
      to = wordOf(values[1]);
    } else {
      to = values[1].Get<double>();
    }
  }

  void openPanels(const World& world) {
    const Schema& schema = world.schema();
    std::vector<Panel> now;
    std::vector<EntityId> ids;
    world.each(World::bit(schema.component("panel").value_or(0)), ids);
    for (const EntityId id : ids) {
      const auto text = world.text(world.read<TextId>(id, schema.field("document").value_or(0)));
      if (text.empty()) continue;
      const auto old = std::ranges::find(panels_, id, &Panel::id);
      const bool same = old != panels_.end() && old->document == text;
      now.push_back({.id = id,
                     .document = std::string(text),
                     .layer = world.read<double>(id, schema.field("layer").value_or(0)),
                     .grabs = world.read<bool>(id, schema.field("grabs").value_or(0)),
                     .open = same ? std::exchange(old->open, nullptr) : nullptr});
    }
    for (const Panel& gone : panels_) close(gone.open);
    panels_ = std::move(now);
    // Quem tem a mesma camada fica na ordem de lugar.
    std::ranges::stable_sort(panels_, {}, &Panel::layer);
    for (Panel& panel : panels_) {
      if (panel.open == nullptr) load(panel);
    }
    arrange();
  }

  void findStills(const World& world) {
    const Schema& schema = world.schema();
    std::vector<EntityId> ids;
    world.each(World::bit(schema.component("still").value_or(0)), ids);
    std::map<std::string, Painter::WantedStill> wanted;
    for (const EntityId id : ids) {
      const auto name = world.text(world.read<TextId>(id, schema.field("still").value_or(0)));
      const bool kept = world.read<bool>(id, schema.field("stillKept").value_or(0));
      const auto plain = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
               c == '-';
      };
      if (kept && !std::ranges::all_of(name, plain)) {
        desk_.fail(
            {std::format("uma foto guardada só tem letras sem acento, números, - e _ no nome: “{}”", name)});
        continue;
      }
      if (!name.empty())
        wanted.insert_or_assign(std::string(name), Painter::WantedStill{.id = id, .kept = kept});
    }
    painter_.wantStills(wanted);
  }

  void findCaptions(const World& world) {
    std::vector<Inspected::Row> lines;
    if (stateField<bool>(world, "captions")) {
      const Schema& schema = world.schema();
      std::vector<EntityId> ids;
      world.each(World::bit(schema.component("caption").value_or(0)), ids);
      const auto text = [&](EntityId id, std::string_view field) {
        const std::string found(world.text(world.read<TextId>(id, schema.field(field).value_or(0))));
        return desk_.translator().count(found, 0).value_or(found);
      };
      for (const EntityId id : ids) lines.push_back({.name = text(id, "saidBy"), .value = text(id, "says")});
    }
    own_->caption(std::move(lines), letters_);
  }

  void close(Rml::ElementDocument* document) {
    if (document == nullptr) return;
    if (document == shown_) shown_ = nullptr;
    document->Hide();  // sem isto ela segura o foco até ser fechada de vez
    document->Close();
  }

  void load(Panel& panel) {
    close(panel.open);
    panel.open = context_->LoadDocument(panel.document);
    if (panel.open == nullptr) {
      desk_.fail({"interface: não consegui abrir", panel.document});
      return;
    }
    const Rml::StyleSheetContainer* const own = panel.open->GetStyleSheetContainer();
    panel.open->SetStyleSheetContainer(own != nullptr ? base_->CombineStyleSheetContainer(*own) : base_);
    panel.open->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
  }

  // A tela que recebe os botões: a mais à frente que os pede.
  [[nodiscard]] const Panel* top() const {
    const auto found = std::ranges::find_if(panels_.rbegin(), panels_.rend(), [](const Panel& panel) {
      return panel.grabs && panel.open != nullptr;
    });
    return found == panels_.rend() ? nullptr : &*found;
  }

  // Põe as telas em ordem e dá o foco à certa.
  void arrange() {
    float depth = 0;
    for (const Panel& panel : panels_) {
      if (panel.open == nullptr) continue;
      panel.open->SetClass("pad", hands_.pad());  // body.pad no RCSS: há um controle em uso
      panel.open->SetProperty(Rml::PropertyId::ZIndex, Rml::Property(++depth, Rml::Unit::NUMBER));
      panel.open->SetProperty(Rml::PropertyId::FontSize,
                              Rml::Property(static_cast<float>(16 * letters_), Rml::Unit::DP));
    }
    const Panel* const first = top();
    Rml::ElementDocument* const wanted = first != nullptr ? first->open : nullptr;
    if (wanted == shown_) return;
    if (shown_ != nullptr) shown_->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    if (wanted == nullptr) {
      if (Rml::Element* const focus = context_->GetFocusElement()) focus->Blur();
    } else {
      const bool known = wanted->GetFocusLeafNode() != wanted;
      wanted->Show(Rml::ModalFlag::Modal, known ? Rml::FocusFlag::Keep : Rml::FocusFlag::Auto);
    }
    shown_ = wanted;
    ++changes_;
  }

  // Quem joga com controle precisa sempre ver onde está: se o foco sumiu, vai para o marcado com autofocus ou
  // para o primeiro que puder.
  void findFocus() {
    if (shown_ == nullptr) return;
    Rml::Element* const focus = shown_->GetFocusLeafNode();
    if (focus != shown_ && focus->IsVisible(true)) {
      // Uma tela que se fechou pode ter levado o foco com ela.
      if (context_->GetFocusElement() != focus) focus->Focus(true);
      return;
    }
    shown_->Show(Rml::ModalFlag::Modal, Rml::FocusFlag::Auto);
    if (shown_->GetFocusLeafNode() == shown_) context_->ProcessKeyDown(Rml::Input::KI_TAB, 0);
  }

  // Com o mouse, o foco segue o ponteiro: nunca há dois itens acesos.
  void focusUnderPointer() {
    for (Rml::Element* at = context_->GetHoverElement(); at != nullptr; at = at->GetParentNode()) {
      if (at->GetComputedValues().tab_index() != Rml::Style::TabIndex::Auto) continue;
      if (!at->IsPseudoClassSet("focus")) at->Focus(true);
      return;
    }
  }

  Hands hands_;
  Desk desk_;
  Painter painter_;
  Files files_;
  Rml::SharedPtr<Rml::StyleSheetContainer> base_;
  Rml::Context* context_ = nullptr;
  std::unique_ptr<OwnScreens> own_;
  std::unique_ptr<Model> model_;
  Rml::DataModelHandle handle_;
  std::uint64_t schema_ = 0;
  double letters_ = 1;
  std::vector<Panel> panels_;              // da de trás para a da frente
  Rml::ElementDocument* shown_ = nullptr;  // a que tem o foco
  std::uint64_t changes_ = 0;              // quantas vezes ela foi trocada
  Overlay overlay_;
  Actions asked_;
  bool listens_ = false;
  std::optional<std::array<float, 2>> at_;
  bool pressed_ = false;
};

}  // namespace

Result<std::unique_ptr<Interface>> Interface::open(const ReadAsset& read, Hands hands) {
  return std::make_unique<Screens>(read, std::move(hands));
}

}  // namespace adam
