#include "plataforma/program.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_stdinc.h>

#include <cstddef>
#include <expected>
#include <string>
#include <vector>

#include "base/error.hpp"

namespace adam {

Result<ProgramOutput> runProgram(const std::vector<std::string>& words) {
  std::vector<const char*> args;
  args.reserve(words.size() + 1);
  for (const std::string& word : words) args.push_back(word.c_str());
  args.push_back(nullptr);
  const SDL_PropertiesID how = SDL_CreateProperties();
  SDL_SetPointerProperty(how, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, static_cast<void*>(args.data()));
  SDL_SetNumberProperty(how, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
  SDL_SetBooleanProperty(how, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
  SDL_Process* const process = SDL_CreateProcessWithProperties(how);
  SDL_DestroyProperties(how);
  if (process == nullptr) {
    return std::unexpected(Error{"não consegui rodar " + words.front() + ": " + SDL_GetError()});
  }
  ProgramOutput out;
  std::size_t size = 0;
  void* const text = SDL_ReadProcess(process, &size, &out.code);
  if (text != nullptr) out.text.assign(static_cast<const char*>(text), size);
  SDL_free(text);
  SDL_DestroyProcess(process);
  if (text == nullptr) return std::unexpected(Error{"não consegui ouvir " + words.front()});
  return out;
}

std::string programFolder() {
  const char* const folder = SDL_GetBasePath();
  return folder == nullptr ? "" : folder;
}

}  // namespace adam
