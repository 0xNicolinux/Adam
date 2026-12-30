#include "interface/own.hpp"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataTypes.h>
#include <RmlUi/Core/DataVariable.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/StyleSheetContainer.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Unit.h>
#include <RmlUi/Core/Variant.h>

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "interface/interface.hpp"

namespace adam {
namespace {

constexpr const char* captionsPage = R"~(<rml><head><style>
body { font-family: adam; color: #fff; pointer-events: none; }
#all { position: absolute; bottom: 7%; left: 15%; width: 70%; text-align: center; }
.line { margin-top: 6dp; }
.line span { display: inline-block; padding: 5dp 16dp; border-radius: 6dp; background-color: #000000b8; font-size: 1.9rem; }
b { color: #ffd98a; font-weight: normal; }
</style></head><body data-model="own">
<div id="all"><div class="line" data-for="one : lines"><span><b data-if="one.name != ''">{{ one.name }}: </b>{{ one.value }}</span></div></div>
</body></rml>)~";

constexpr const char* inspectorPage = R"~(<rml><head><style>
body { font-family: adam; font-size: 15dp; color: #d8dde4; pointer-events: none; }
#all { position: absolute; left: 0; top: 0; bottom: 0; width: 460dp; padding: 14dp; box-sizing: border-box; background-color: #12161dea; pointer-events: auto; display: flex; flex-direction: column; }
#head { font-size: 17dp; color: #fff; }
#keys { color: #8b95a3; margin: 4dp 0 10dp 0; }
.row { display: flex; justify-content: space-between; padding: 1dp 6dp; border-radius: 3dp; }
.row span { max-width: 300dp; }
.value { color: #ffd98a; text-align: right; }
.title { color: #7fc7ff; margin-top: 7dp; }
#costs { max-height: 34%; overflow-y: auto; border-bottom: 1dp #39424f; padding-bottom: 8dp; }
#filter { width: 100%; margin: 10dp 0 6dp 0; padding: 5dp 8dp; background-color: #1f2631; border: 1dp #39424f; border-radius: 4dp; cursor: text; }
#filter:focus { border-color: #7fc7ff; }
#objects { flex: 2 1 0; overflow-y: auto; border-bottom: 1dp #39424f; }
#objects .row:hover { background-color: #2a3341; }
#objects .value { color: #8b95a3; }
.chosen { background-color: #2f4a66; }
#fields { flex: 3 1 0; overflow-y: auto; }
</style></head><body data-model="own">
<div id="all">
<div id="head">{{ head }}</div>
<div id="keys">F1 fecha   F2 pausa   F3 anda um passo</div>
<div id="costs"><div class="row" data-for="one : costs" data-class-title="one.value == ''"><span>{{ one.name }}</span><span class="value">{{ one.value }}</span></div></div>
<input id="filter" type="text" placeholder="filtrar por nome ou componente" data-value="filter"/>
<div id="objects"><div class="row" data-for="one, i : objects" data-class-chosen="one.chosen" data-event-click="pick(i)"><span>{{ one.name }}</span><span class="value">{{ one.value }}</span></div></div>
<div id="fields"><div class="row" data-for="one : fields" data-class-title="one.value == ''"><span>{{ one.name }}</span><span class="value">{{ one.value }}</span></div></div>
</div></body></rml>)~";

constexpr const char* meterPage = R"~(<rml><head><style>
body { font-family: adam; font-size: 15dp; color: #d8dde4; pointer-events: none; }
#all { position: absolute; right: 10dp; bottom: 8dp; padding: 2dp 8dp; border-radius: 4dp; background-color: #12161db0; }
</style></head><body data-model="own"><div id="all">{{ measured }}</div></body></rml>)~";

class Cell final : public Rml::VariableDefinition {
 public:
  Cell() : VariableDefinition(Rml::DataVariableType::Scalar) {}
  bool Get(void* ptr, Rml::Variant& out) override {
    out = *static_cast<const std::string*>(ptr);
    return true;
  }
};

class Mark final : public Rml::VariableDefinition {
 public:
  Mark() : VariableDefinition(Rml::DataVariableType::Scalar) {}
  bool Get(void* ptr, Rml::Variant& out) override {
    out = *static_cast<const bool*>(ptr);
    return true;
  }
};

class RowFields final : public Rml::VariableDefinition {
 public:
  RowFields() : VariableDefinition(Rml::DataVariableType::Struct) {}
  Rml::DataVariable Child(void* ptr, const Rml::DataAddressEntry& address) override {
    auto& row = *static_cast<Inspected::Row*>(ptr);
    if (address.name == "chosen") return {&mark_, &row.chosen};
    return {&cell_, address.name == "name" ? &row.name : &row.value};
  }

 private:
  Cell cell_;
  Mark mark_;
};

}  // namespace

// Quando a lista encolhe, as linhas que saem ainda são consultadas uma última vez: elas valem vazio, sem
// reclamar.
class OwnScreens::Rows final : public Rml::VariableDefinition {
 public:
  Rows() : VariableDefinition(Rml::DataVariableType::Array) {}
  int Size(void* ptr) override {
    return static_cast<int>(static_cast<std::vector<Inspected::Row>*>(ptr)->size());
  }
  Rml::DataVariable Child(void* ptr, const Rml::DataAddressEntry& address) override {
    if (address.name == "size") return Rml::MakeLiteralIntVariable(Size(ptr));
    auto& rows = *static_cast<std::vector<Inspected::Row>*>(ptr);
    const bool here = address.index >= 0 && address.index < Size(ptr);
    return {&fields_, here ? &rows[static_cast<std::size_t>(address.index)] : &gone_};
  }

 private:
  RowFields fields_;
  Inspected::Row gone_;
};

OwnScreens::~OwnScreens() = default;

OwnScreens::OwnScreens(const Rml::SharedPtr<Rml::StyleSheetContainer>& base)
    : context_(Rml::CreateContext("adam:own", {1920, 1080})), rows_(std::make_unique<Rows>()) {
  Rml::DataModelConstructor made = context_->CreateDataModel("own");
  made.BindCustomDataVariable("lines", {rows_.get(), &lines_});
  made.Bind("head", &seen_.head);
  made.BindCustomDataVariable("costs", {rows_.get(), &seen_.costs});
  made.BindCustomDataVariable("objects", {rows_.get(), &seen_.objects});
  made.BindCustomDataVariable("fields", {rows_.get(), &seen_.fields});
  made.Bind("filter", &filter_);
  made.Bind("measured", &measured_);
  made.BindEventCallback("pick", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
    if (!values.empty()) picked_ = values[0].Get<std::size_t>();
  });
  handle_ = made.GetModelHandle();
  const auto open = [&](const char* page) {
    Rml::ElementDocument* const document = context_->LoadDocumentFromMemory(page);
    const Rml::StyleSheetContainer* const own = document->GetStyleSheetContainer();
    if (own != nullptr) document->SetStyleSheetContainer(base->CombineStyleSheetContainer(*own));
    return document;
  };
  captions_ = open(captionsPage);
  inspector_ = open(inspectorPage);
  meter_ = open(meterPage);
}

void OwnScreens::caption(std::vector<Inspected::Row> lines, double letters) {
  if (lines.empty() && lines_.empty()) return;
  lines_ = std::move(lines);
  handle_.DirtyVariable("lines");
  captions_->SetProperty(Rml::PropertyId::FontSize,
                         Rml::Property(static_cast<float>(16 * letters), Rml::Unit::DP));
  if (lines_.empty()) {
    captions_->Hide();
  } else {
    captions_->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
  }
}

void OwnScreens::measure(const std::string& text) {
  if (text == measured_) return;
  if (measured_.empty()) meter_->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
  if (text.empty()) meter_->Hide();
  measured_ = text;
  handle_.DirtyVariable("measured");
}

void OwnScreens::inspect(const Inspected* seen) {
  if (seen == nullptr) {
    if (std::exchange(open_, false)) inspector_->Hide();
    return;
  }
  seen_ = *seen;
  for (const char* const name : {"head", "costs", "objects", "fields"}) handle_.DirtyVariable(name);
  if (!std::exchange(open_, true)) inspector_->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
}

void OwnScreens::draw(Extent size, float ratio) {
  if (!open_ && lines_.empty() && measured_.empty()) return;
  context_->SetDimensions({static_cast<int>(size.width), static_cast<int>(size.height)});
  context_->SetDensityIndependentPixelRatio(ratio);
  context_->Update();
  context_->Render();
}

bool OwnScreens::touch(std::optional<std::array<float, 2>> at, bool pressed, float wheel) {
  if (!open_) return false;
  if (at) {
    context_->ProcessMouseMove(static_cast<int>((*at)[0]), static_cast<int>((*at)[1]), 0);
  } else {
    context_->ProcessMouseLeave();
  }
  const bool over = context_->IsMouseInteracting();
  if (pressed && !pressed_) {
    context_->ProcessMouseButtonDown(0, 0);
    // Um clique no jogo devolve o teclado a ele.
    if (Rml::Element* const focus = over ? nullptr : context_->GetFocusElement()) focus->Blur();
  }
  if (!pressed && pressed_) context_->ProcessMouseButtonUp(0, 0);
  if (over && wheel != 0) context_->ProcessMouseWheel(-wheel, 0);
  pressed_ = pressed;
  return over;
}

InspectorAsk OwnScreens::ask() { return {.filter = filter_, .picked = std::exchange(picked_, std::nullopt)}; }

}  // namespace adam
