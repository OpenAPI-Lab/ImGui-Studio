#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ImGuiStudio::Code {
enum class Language { Text, C, Cpp, CSharp, Rust, Java, Python };
enum class Role {
  Text, Directive, Import, Keyword, Type, TypeDeclaration, Function, Variable, Parameter,
  Constant, Number, String, Comment, Operator, Count
};
struct Span {
  uint32_t start, end;
  Role role;
};

struct Source {
  Source(uint64_t revision, std::string_view text, Language language, std::string location);
  uint64_t revision;
  std::string text;
  Language language;
  std::string location;
  std::vector<uint32_t> lines;
  uint32_t longestLine = 0;
  std::string_view line(size_t index) const;
  uint32_t row(uint32_t offset) const;
};

struct Edit { uint32_t first, oldEnd, newEnd; };
Edit difference(const Source& previous, const Source& current);

struct Tokens {
  uint64_t revision = 0;
  uint32_t first = 0, last = 0;
  std::vector<Span> spans;
};
std::vector<Span> merge(const std::vector<Span>& syntax, const std::vector<Span>& semantic);

class Highlight {
 public:
  using ReadyCallback = void (*)();
  explicit Highlight(ReadyCallback ready = nullptr);
  ~Highlight();
  const std::shared_ptr<const Source>& observe(std::string_view text, Language language,
                                               std::string_view location = {});
  void request(uint32_t first, uint32_t last);
  std::shared_ptr<const Tokens> result() const;
  std::shared_ptr<const Tokens> withSemantic(std::shared_ptr<const Tokens> semantic);

 private:
  struct Worker;
  ReadyCallback ready_;
  std::unique_ptr<Worker> worker_;
  std::shared_ptr<const Source> source_;
  uint64_t revision_ = 0;
  std::shared_ptr<const Tokens> lastSyntax_, lastSemantic_, composite_;
};
} // namespace ImGuiStudio::Code
