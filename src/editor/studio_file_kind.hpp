#pragma once

#include "studio_code.hpp"
#include "studio_design.hpp"

namespace ImGuiStudio {
struct StudioFileKind {
  StudioGlyph glyph;
  Code::Language language = Code::Language::Text;
  std::string_view badge;
};

inline StudioFileKind studioFileKind(std::string_view filename) {
  using G = StudioGlyph;
  using L = Code::Language;
  if (filename.ends_with(".C")) return {G::FileData,L::Cpp,"C++"};
  std::string name(filename.substr(filename.find_last_of("/\\")+1));
  for (auto& c : name) if (c>='A' && c<='Z') c += 'a'-'A';
  if (name=="cmakelists.txt" || name=="cmakepresets.json") return {G::FileSettings,L::Text,"CM"};
  if (name=="readme" || name=="license") return {G::FileText};
  const auto dot=name.rfind('.');
  const auto ext=dot==name.npos ? std::string_view{} : std::string_view(name).substr(dot);
  const auto oneOf=[&](std::initializer_list<std::string_view> formats) {
    return std::find(formats.begin(),formats.end(),ext)!=formats.end();
  };
  if (ext==".c") return {G::FileData,L::C,"C"};
  if (oneOf({".cc",".cpp",".cxx",".c++",".hpp",".hh",".hxx",".h",".ipp",".inl",".ixx",".cppm"}))
    return {G::FileData,L::Cpp,"C++"};
  if (oneOf({".cs",".csx"})) return {G::FileData,L::CSharp,"C#"};
  if (ext==".rs") return {G::FileData,L::Rust,"RS"};
  if (ext==".java") return {G::FileData,L::Java,"JV"};
  if (oneOf({".py",".pyi",".pyw"})) return {G::FileData,L::Python,"PY"};
  if (oneOf({".js",".mjs",".cjs",".jsx"})) return {G::JavaScript};
  if (oneOf({".ts",".mts",".cts",".tsx"})) return {G::TypeScript};
  if (oneOf({".html",".htm"})) return {G::Html};
  if (ext==".css") return {G::Css};
  if (oneOf({".json",".jsonc"})) return {G::Json};
  if (oneOf({".xml",".xsd",".xsl"})) return {G::Xml};
  if (ext==".sql") return {G::Sql};
  if (oneOf({".md",".markdown"})) return {G::Markdown};
  if (oneOf({".txt",".log"})) return {G::FileText};
  if (ext==".cmake") return {G::FileSettings,L::Text,"CM"};
  if (oneOf({".png",".jpg",".jpeg",".bmp",".ico",".gif",".svg",".webp",".tif",".tiff"})) return {G::Image};
  if (oneOf({".yaml",".yml",".toml",".ini",".cfg",".conf",".env",".editorconfig",".props",".csproj",".targets"}))
    return {G::FileSettings};
  if (oneOf({".zip",".rar",".7z",".gz",".tgz",".tar",".xz"})) return {G::FileArchive};
  if (oneOf({".exe",".com",".app"})) return {G::TerminalFile};
  if (oneOf({".dll",".so",".dylib",".lib",".a",".jar"}) || name.find(".so.")!=name.npos) return {G::LibraryFile};
  if (ext==".bin") return {G::BinaryFile};
  return {G::File};
}
} // namespace ImGuiStudio
