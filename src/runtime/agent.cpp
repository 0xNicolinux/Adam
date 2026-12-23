#include "agent.hpp"
#include <iostream>
#include <sstream>

namespace adam {
J errorReply(const std::string &message) {
  J error;
  error["error"] = message;
  return error;
}
static J command(const std::string &line) {
  std::istringstream in(line);
  return parse(in);
}
void serveSession(std::istream &in, std::ostream &out, AgentSession &session) {
  std::string line;
  while (std::getline(in, line)) {
    J cmd = command(line);
    if (session.restores(cmd)) {
      try {
        session.restore(cmd);
      } catch (const std::exception &e) {
        out << dump(errorReply(e.what())) << std::endl;
        continue;
      }
    }
    int steps = cmd.get("steps", 0).asInt();
    check(steps >= 0 && steps <= 100000, "steps out of range");
    session.begin(cmd);
    auto input = cmd.get("input", J(Json::objectValue));
    for (int k = 0; k < steps; k++)
      session.tick(input);
    if (cmd.isMember("save"))
      session.save(cmd["save"].asString());
    session.settle();
    if (cmd.isMember("shot"))
      session.shot(cmd["shot"].asString());
    out << dump(session.reply(cmd)) << std::endl;
  }
}
void serveCommands(std::istream &in, std::ostream &out,
                   const std::function<J(const J &)> &handle) {
  std::string line;
  while (std::getline(in, line)) {
    try {
      out << dump(handle(command(line))) << std::endl;
    } catch (const std::exception &e) {
      out << dump(errorReply(e.what())) << std::endl;
    }
  }
}
} // namespace adam
