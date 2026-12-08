#pragma once

#include "studio_project_io.hpp"

namespace ImGuiStudio {

inline constexpr size_t projectFontByteLimit = 2 * 1024 * 1024;
inline constexpr size_t projectFontNoticeLimit = 64 * 1024;
inline constexpr size_t projectFontRecordLimit = projectFontByteLimit + projectFontNoticeLimit + 4096;
// BMP ranges supported by Studio's Dear ImGui build. Unmapped glyphs use the atlas fallback.
inline constexpr unsigned projectFontRanges[]{
  0x20,0x052f,0x1100,0x11ff,0x2000,0x206f,0x20a0,0x20cf,0x3000,0x31ff,
  0x3400,0x4dbf,0x4e00,0x9fff,0xac00,0xd7a3,0xff00,0xffef,0
};

// Accept standalone TrueType outline fonts. Check the sfnt table directory and
// basic metrics before handing a user-selected file to the existing atlas builder.
inline std::optional<unsigned> projectFontEmbeddingFlags(std::string_view bytes) {
  if (bytes.size() < 12 || bytes.size() > projectFontByteLimit ||
      bytes.substr(0,4) != std::string_view("\0\1\0\0",4)) return {};
  const auto byte = [&](size_t i) { return static_cast<unsigned>(static_cast<unsigned char>(bytes[i])); };
  const auto word = [&](size_t i) { return (byte(i)<<8) | byte(i+1); };
  const auto dword = [&](size_t i) { return (word(i)<<16) | word(i+2); };
  const auto count = word(4);
  if (count == 0 || count > (bytes.size()-12)/16) return {};
  struct Table { size_t offset = 0, length = 0; };
  constexpr std::string_view names[]{"head","hhea","hmtx","maxp","cmap","loca","glyf","OS/2"};
  std::array<Table,std::size(names)> tables{};
  for (size_t i=0;i<count;++i) {
    const size_t record = 12+i*16;
    const size_t offset = dword(record+8);
    const size_t length = dword(record+12);
    if (offset < 12+count*16 || offset > bytes.size() || length > bytes.size()-offset) return {};
    for (size_t t=0;t<tables.size();++t) {
      if (bytes.substr(record,4) != names[t]) continue;
      if (tables[t].offset) return {};
      tables[t] = {offset,length};
      break;
    }
  }
  const auto& [head,hhea,hmtx,maxp,cmap,loca,glyf,license] = tables;
  if (head.length < 54 || hhea.length < 36 || maxp.length < 6 ||
      cmap.length < 4 || !glyf.length || license.length < 10) return {};
  const auto units = word(head.offset+18);
  const auto locationFormat = word(head.offset+50);
  const auto glyphCount = word(maxp.offset+4);
  const auto metrics = word(hhea.offset+34);
  if (units < 16 || units > 16384 || locationFormat > 1 ||
      !metrics || metrics > glyphCount ||
      hmtx.length < metrics*4 + (glyphCount-metrics)*2) return {};
  const unsigned stride = locationFormat ? 4 : 2;
  if (loca.length < (glyphCount+1)*stride) return {};
  size_t previous = 0;
  for (size_t i=0;i<=glyphCount;++i) {
    const auto at = loca.offset+i*stride;
    const size_t offset = locationFormat ? dword(at) : 2*word(at);
    if (offset < previous || offset > glyf.length) return {};
    previous = offset;
  }
  const auto maps = word(cmap.offset+2);
  if (maps == 0 || maps > (cmap.length-4)/8) return {};
  bool unicodeMap = false;
  for (size_t i=0;i<maps;++i) {
    const auto at = cmap.offset+4+8*i;
    const size_t offset = dword(at+4);
    if (offset > cmap.length-2) return {};
    const size_t start = cmap.offset+offset;
    const auto format = word(start);
    const size_t remaining = cmap.length-offset;
    if (format == 4) {
      if (remaining < 16) return {};
      const auto length = word(start+2);
      const auto segments = word(start+6);
      if (length > remaining || length < 16 || segments < 2 || segments % 2 != 0 ||
          16 + segments*4 > length) return {};
    }
    if (format == 12 && (remaining < 16 || dword(start+4) > remaining || dword(start+4) < 16 ||
        dword(start+12) > (dword(start+4)-16)/12)) return {};
    const auto platform = word(at);
    const auto encoding = word(at+2);
    if ((platform == 0 || (platform == 3 && (encoding == 1 || encoding == 10))) &&
        (format == 4 || format == 12)) unicodeMap = true;
  }
  if (!unicodeMap) return {};
  return word(license.offset+8);
}

inline bool usableFontNotice(std::string_view notice) {
  if (notice.size() > projectFontNoticeLimit || notice.find('\0') != notice.npos ||
      notice.find_first_not_of(" \t\r\n") == notice.npos) return false;
  try {
    // The JSON writer validates UTF-8 and rejects truncated code points.
    nlohmann::json(notice).dump();
    return true;
  } catch (const nlohmann::json::exception&) { return false; }
}

struct ProjectFontAsset {
  std::string id, name, bytes, notice;
  bool distributionConfirmed = false;
  bool commercialRestricted = false;
  unsigned embeddingFlags = 0;
  std::string catalogVersion{};

  bool canDistribute() const {
    return !bytes.empty() && distributionConfirmed && !commercialRestricted &&
      embeddingFlags == 0 && !notice.empty();
  }
};

inline std::filesystem::path projectFontDirectory(const std::filesystem::path& state) {
  return state / "project-fonts";
}

// Each record keeps file bytes, original legal text and the user's declarations
// in the same atomic write. A project contains only the ID, never the file bytes.
inline ProjectSaveResult saveProjectFont(const std::filesystem::path& state, const ProjectFontAsset& font, bool replaceCatalog = false) {
  try {
    const auto flags = projectFontEmbeddingFlags(font.bytes);
    if (state.empty() || !validProjectFontId(font.id) || font.name.empty() || font.name.size() > 512 ||
        font.name.find('\0') != font.name.npos || !flags || font.catalogVersion.size() > 64 ||
        (replaceCatalog && font.catalogVersion.empty()) ||
        (!font.notice.empty() && !usableFontNotice(font.notice)) ||
        (font.distributionConfirmed && (font.commercialRestricted || *flags != 0 || font.notice.empty())))
      return {false,"Invalid TrueType font or distribution information."};
    const nlohmann::json value{{"version",1},{"name",font.name},{"notice",font.notice},
      {"catalogVersion",font.catalogVersion},{"distributionConfirmed",font.distributionConfirmed},{"commercialRestricted",font.commercialRestricted},
      {"data",nlohmann::json::binary(std::vector<uint8_t>(font.bytes.begin(),font.bytes.end()))}};
    const auto binary = nlohmann::json::to_cbor(value);
    const auto folder = projectFontDirectory(state);
    std::filesystem::create_directories(folder);
    return writeTextFileAtomically(std::string(binary.begin(),binary.end()),folder/(font.id+".cbor"),
                                  projectFontRecordLimit,replaceCatalog);
  } catch (const std::exception& error) { return {false,error.what()}; }
}

inline std::optional<ProjectFontAsset> loadProjectFont(const std::filesystem::path& state, const std::string& id) {
  if (state.empty() || !validProjectFontId(id)) return {};
  try {
    const auto file = readTextFile(projectFontDirectory(state)/(id+".cbor"),projectFontRecordLimit);
    if (!file) return {};
    const auto record = nlohmann::json::from_cbor(file.text,false,false);
    if (!record.is_object() || record.value("version",0) != 1) return {};
    const auto& raw = record.at("data").get_binary();
    ProjectFontAsset result{id,record.at("name").get<std::string>(),
      std::string(raw.begin(),raw.end()),record.at("notice").get<std::string>(),
      record.at("distributionConfirmed").get<bool>(),record.at("commercialRestricted").get<bool>()};
    const auto flags = projectFontEmbeddingFlags(result.bytes);
    if (result.name.empty() || result.name.size() > 512 || result.name.find('\0') != result.name.npos ||
        !flags || (!result.notice.empty() && !usableFontNotice(result.notice))) return {};
    result.embeddingFlags = *flags;
    result.catalogVersion = record.value("catalogVersion",std::string{});
    if (result.catalogVersion.size() > 64) return {};
    return result;
  } catch (const std::exception&) { return {}; }
}

inline std::vector<std::string> listProjectFontIds(const std::filesystem::path& state) {
  std::vector<std::string> ids;
  if (state.empty()) return ids;
  std::error_code error;
  std::filesystem::directory_iterator it(projectFontDirectory(state),error), end;
  for (; !error && it != end; it.increment(error)) {
    const auto& path = it->path();
    if (path.extension() != ".cbor") continue;
    auto id = pathToUtf8(path.stem());
    if (validProjectFontId(id)) ids.push_back(std::move(id));
  }
  std::sort(ids.begin(),ids.end());
  return ids;
}

} // namespace ImGuiStudio
