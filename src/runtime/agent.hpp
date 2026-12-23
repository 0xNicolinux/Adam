#pragma once
#include "core/json.hpp"
#include <functional>
#include <iosfwd>

// Protocolo JSONL do agente: um comando por linha, uma resposta por linha.
namespace adam {
J errorReply(const std::string &message);

// O que cada runtime faz com as partes de um comando de partida.
class AgentSession {
public:
  virtual ~AgentSession() = default;
  // Comandos que trocam o estado antes dos passos (load, reload).
  virtual bool restores(const J &cmd) const { return cmd.isMember("load"); }
  // Uma falha aqui vira {"error": ...} e a partida continua.
  virtual void restore(const J &cmd) = 0;
  virtual void begin(const J &) {}
  virtual void tick(const J &input) = 0;
  virtual void save(const std::string &path) = 0;
  // Chamado depois dos passos e do save, antes da captura.
  virtual void settle() {}
  virtual void shot(const std::string &path) = 0;
  virtual J reply(const J &cmd) = 0;
};

// Lê {"load"?, "steps"?, "input"?, "save"?, "shot"?} até o fim da entrada.
// Comando inválido ou falha nas regras encerra o processo.
void serveSession(std::istream &in, std::ostream &out, AgentSession &session);

// Para ferramentas: qualquer falha vira resposta de erro.
void serveCommands(std::istream &in, std::ostream &out,
                   const std::function<J(const J &)> &handle);
} // namespace adam
