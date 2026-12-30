#pragma once
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataVariable.h>
#include <RmlUi/Core/Types.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// O mundo como os documentos o veem, em {{ }} e nos atributos data-*. "state.score" é um campo do objeto
// state, e o nome de um componente é a lista dos objetos que o têm: data-for="b : boat" dá "b.speed".
// De um vetor se lê x, y e z; de uma referência a outro objeto, os campos dele. Só se lê: quem muda o mundo
// são as regras.
class Model {
 public:
  // Põe os nomes no modelo do RmlUi. Os componentes não podem mudar depois disso.
  void bind(Rml::DataModelConstructor& to, const Schema& schema);
  // O mundo de agora. Ele precisa durar até a próxima chamada.
  void follow(const World& world);

 private:
  class Entity;
  class List;
  class Scalar;
  class Vector;
  class Nothing;
  class Gone;

  Rml::DataVariable object(EntityId id);
  Rml::DataVariable field(EntityId id, const std::string& name);

  const World* world_ = nullptr;
  std::deque<EntityId> seen_;  // o RmlUi carrega endereços daqui enquanto faz uma conta
  std::unique_ptr<Rml::VariableDefinition> entity_, nothing_, gone_;
  std::vector<std::unique_ptr<Rml::VariableDefinition>> lists_, fields_;
  const std::vector<EntityId>& members(std::size_t component);
  std::vector<std::optional<std::vector<EntityId>>> members_;  // por componente; vazio: ainda não se pediu
};

}  // namespace adam
