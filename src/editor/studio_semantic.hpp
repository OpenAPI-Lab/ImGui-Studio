#pragma once

#include "studio_code.hpp"
#include <filesystem>

namespace ImGuiStudio::Code {
// An opt-in local server enriches an immutable revision. Only the worker owns
// the process and the protocol buffers.
class Semantic {
 public:
  Semantic();
  ~Semantic();
  void observe(const std::shared_ptr<const Source>& source, const std::filesystem::path& workspace);
  void clear();
  std::shared_ptr<const Tokens> result(const Source& source) const;

 private:
  struct Worker;
  std::unique_ptr<Worker> worker_;
};

enum class PositionEncoding { Utf8, Utf16, Utf32 };
bool tokenOffset(const Source& source, uint32_t row, uint32_t column, PositionEncoding encoding, uint32_t& offset);
} // namespace ImGuiStudio::Code
