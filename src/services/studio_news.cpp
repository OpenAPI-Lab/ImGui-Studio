#include "studio_news.hpp"

#include <algorithm>
#include <charconv>
#include <imgui.h>
#include <imgui_internal.h>

namespace ImGuiStudio {
namespace {
using namespace std::chrono;
constexpr auto refresh = hours(6);
constexpr auto retry = minutes(15);
constexpr auto retention = days(90);

NewsTime nowUtc() { return floor<seconds>(system_clock::now()); }

bool idValid(std::string_view id) {
  return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == id.npos;
}
bool langValid(std::string_view lang) {
  return lang.size() >= 2 && lang.size() <= 24 &&
    lang.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == lang.npos;
}
std::string_view takeLine(std::string_view& bytes) {
  const auto end = bytes.find('\n');
  auto line = bytes.substr(0,end);
  bytes.remove_prefix(end == bytes.npos ? bytes.size() : end+1);
  if (line.ends_with('\r')) line.remove_suffix(1);
  return line;
}
bool number(std::string_view text, auto& result) {
  const auto parsed = std::from_chars(text.data(),text.data()+text.size(),result);
  return parsed.ec == std::errc{} && parsed.ptr == text.data()+text.size();
}
bool plain(std::string_view text, bool multiline) {
  if (text.empty()) return false;
  const char* p = text.data();
  const char* end = p + text.size();
  while (p < end) {
    unsigned code = 0;
    const int length = ImTextCharFromUtf8(&code,p,end);
    if (length <= 0 || length > end-p || (code == 0xfffd && length != 3) ||
        (code == 0xfffd && std::string_view(p,3) != "\xef\xbf\xbd") ||
        (code < 32 && !(multiline && code == 10)) || (code >= 127 && code <= 159)) return false;
    p += length;
  }
  return true;
}
bool linkValid(std::string_view url) {
  constexpr std::string_view base = "https://github.com/OpenAPI-Lab/ImGui-Studio";
  return url.size() <= 512 && (url == base ||
    (url.starts_with(base) && url.size() > base.size() && url[base.size()] == '/')) &&
    url.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~:/?#[]@!$&'()*+,;=%") == url.npos &&
    url.find("..") == url.npos && url.find('%') == url.npos;
}
std::optional<std::string> unescape(std::string_view encoded, size_t limit, bool multiline) {
  if (encoded.size() > limit*2) return {};
  std::string value;
  for (size_t i=0; i<encoded.size(); ++i) {
    if (encoded[i]!='\\') value += encoded[i];
    else {
      if (++i==encoded.size()) return {};
      if (encoded[i]=='\\') value += '\\';
      else if (encoded[i]=='n' && multiline) value += '\n';
      else return {};
    }
  }
  if (value.size() > limit || !plain(value,multiline)) return {};
  return value;
}
std::optional<StudioAnnouncement> parseBlock(std::string_view block) {
  if (block.size() > 64*1024 || takeLine(block)!="[ANNOUNCEMENT]") return {};
  StudioAnnouncement item;
  std::set<std::string,std::less<>> seen;
  bool dated = false;
  while (!block.empty()) {
    const auto line=takeLine(block);
    const auto sep=line.find('=');
    if (sep==line.npos || sep>48 || !seen.emplace(line.substr(0,sep)).second || seen.size()>40) return {};
    const auto key=line.substr(0,sep), value=line.substr(sep+1);
    if (key=="ID") { if (!idValid(value)) return {}; item.id=value; }
    else if (key=="PUBLISHED" || key=="EXPIRES") {
      const auto time=parseNewsTime(value);
      if (!time) return {};
      if (key=="PUBLISHED") { item.published=*time; dated=true; } else item.expires=time;
    } else if (key=="CATEGORY") {
      if (value!="GENERAL" && value!="IMPORTANT" && value!="RELEASE" && value!="SECURITY" &&
          value!="UPDATE" && value!="PERMANENT" && value!="MARKETPLACE" && value!="FEATURE") return {};
      item.category=value;
    } else if (key=="PRIORITY") {
      if (value!="NORMAL" && value!="HIGH" && value!="CRITICAL") return {};
      item.priority=value;
    } else if (key=="STATE") {
      if (value!="WITHDRAWN") return {};
      item.state=value;
    } else if (key=="REPLACES") { if (!idValid(value)) return {}; item.replaces=value; }
    else if (key=="MIN_VERSION" || key=="MAX_VERSION") {
      if (!compareStudioVersions(value,value)) return {};
      (key=="MIN_VERSION" ? item.minimum : item.maximum)=value;
    } else {
      const auto dot=key.find('.');
      if (dot==key.npos || !langValid(key.substr(dot+1))) return {};
      auto& translated=item.translations[std::string(key.substr(dot+1))];
      const auto field=key.substr(0,dot);
      if (field=="LINK") { if (!linkValid(value)) return {}; translated.link=value; }
      else if (field=="TITLE" || field=="CONTENT") {
        const auto text=unescape(value,field=="TITLE" ? 256 : 4096,field=="CONTENT");
        if (!text) return {};
        (field=="TITLE" ? translated.title : translated.content)=*text;
      } else return {};
    }
  }
  if (item.id.empty() || !dated || item.category.empty() || item.priority.empty() ||
      !item.translations.contains("en") || item.replaces==item.id ||
      (item.expires && *item.expires<=item.published) || (item.category=="UPDATE" && item.maximum.empty()) ||
      (!item.minimum.empty() && !item.maximum.empty() &&
       compareStudioVersions(item.minimum,item.maximum).value_or(0)>0) ||
      std::ranges::any_of(item.translations,[](const auto& pair) {
        return pair.second.title.empty() || pair.second.content.empty();
      })) return {};
  return item;
}
bool validTag(std::string_view tag) {
  return !tag.empty() && tag.size() <= 256 &&
    std::ranges::all_of(tag,[](unsigned char c) { return c >= 33 && c <= 126; });
}
}

std::optional<NewsTime> parseNewsTime(std::string_view text) {
  if (text.size()!=20 || text[4]!='-' || text[7]!='-' || text[10]!='T' ||
      text[13]!=':' || text[16]!=':' || text[19]!='Z') return {};
  for (size_t i : {0,1,2,3,5,6,8,9,11,12,14,15,17,18})
    if (text[i]<'0' || text[i]>'9') return {};
  int y{}, m{}, d{}, h{}, min{}, sec{};
  if (!number(text.substr(0,4),y) || !number(text.substr(5,2),m) ||
      !number(text.substr(8,2),d) || !number(text.substr(11,2),h) ||
      !number(text.substr(14,2),min) || !number(text.substr(17,2),sec)) return {};
  const year_month_day date{year{y},month{static_cast<unsigned>(m)},day{static_cast<unsigned>(d)}};
  if (y<1 || !date.ok() || h>23 || min>59 || sec>59) return {};
  return sys_days{date}+hours{h}+minutes{min}+seconds{sec};
}

std::optional<NewsCatalog> parseNewsCatalog(std::string_view bytes) {
  if (bytes.size()>studioNewsLimit || takeLine(bytes)!="FORMAT_VERSION=1") return {};
  auto revision=takeLine(bytes);
  NewsCatalog result;
  if (!revision.starts_with("REVISION=") || !number(revision.substr(9),result.revision)) return {};
  std::map<std::string,size_t,std::less<>> ids;
  std::set<std::string,std::less<>> duplicates;
  size_t blocks=0;
  while (!bytes.empty()) {
    auto start=bytes;
    if (takeLine(bytes).empty()) continue;
    size_t length=start.size()-bytes.size();
    while (!bytes.empty()) {
      if (takeLine(bytes).empty()) break;
      length=start.size()-bytes.size();
    }
    if (++blocks>2048) return {};
    auto item=parseBlock(start.substr(0,length));
    if (!item) { result.complete=false; continue; }
    if (!ids.emplace(item->id,result.entries.size()).second) {
      duplicates.insert(item->id);
      result.complete=false;
    } else result.entries.push_back(std::move(*item));
  }
  std::erase_if(result.entries,[&](const auto& item) { return duplicates.contains(item.id); });
  ids.clear();
  for (size_t i=0;i<result.entries.size();++i) ids.emplace(result.entries[i].id,i);
  std::set<std::string,std::less<>> replaced;
  for (auto& item : result.entries) {
    if (item.replaces.empty()) continue;
    const auto previous=ids.find(item.replaces);
    if (previous==ids.end() || result.entries[previous->second].state!="WITHDRAWN" ||
        result.entries[previous->second].published>=item.published || !replaced.insert(item.replaces).second) {
      result.complete=false;
      item.state="INVALID";
    }
  }
  std::erase_if(result.entries,[](const auto& item) { return item.state=="INVALID"; });
  std::ranges::sort(result.entries,[](const auto& a,const auto& b) {
    const auto rank=[](const auto& i) { return i.priority=="CRITICAL" ? 2 : i.priority=="HIGH" ? 1 : 0; };
    if (rank(a)!=rank(b)) return rank(a)>rank(b);
    if (a.published!=b.published) return a.published>b.published;
    return a.id<b.id;
  });
  return result;
}

bool acceptsNewsCatalog(const NewsCatalog* current, const NewsCatalog& incoming) {
  if (!current) return incoming.complete || !incoming.entries.empty();
  if (!incoming.complete || incoming.revision<current->revision) return false;
  if (incoming.revision==current->revision && current->complete) return false;
  // A withdrawal is terminal. Catalog edits cannot reuse an old identifier.
  for (const auto& old : current->entries) {
    if (old.state!="WITHDRAWN") continue;
    const auto candidate=std::ranges::find(incoming.entries,old.id,&StudioAnnouncement::id);
    if (candidate!=incoming.entries.end() && candidate->state!="WITHDRAWN") return false;
  }
  return true;
}

const NewsText& StudioAnnouncement::text(std::string_view language) const {
  auto found=translations.find(language);
  if (found==translations.end()) found=translations.find(language.substr(0,language.find('-')));
  return found==translations.end() ? translations.at("en") : found->second;
}
bool StudioAnnouncement::active(NewsTime now,std::string_view version) const {
  if (!state.empty() || published>now || (expires && *expires<=now)) return false;
  if (!minimum.empty() && compareStudioVersions(version,minimum).value_or(-1)<0) return false;
  if (!maximum.empty()) {
    const auto comparison=compareStudioVersions(version,maximum);
    if (!comparison || *comparison>(category=="UPDATE" ? -1 : 0)) return false;
  }
  return true;
}

StudioNews::~StudioNews() { cancel_=true; if (job_.valid()) job_.wait(); }

void StudioNews::load(const std::filesystem::path& state) {
  state_=state;
  if (state_.empty()) return;
  const auto file=state_/"announcements.cache";
  if (const auto cache=readTextFile(file,studioNewsLimit+512); cache) {
    std::string_view body=cache.text;
    const auto tag=takeLine(body);
    if (auto catalog=parseNewsCatalog(body); catalog && catalog->complete) {
      catalog_=std::move(catalog);
      if (validTag(tag)) etag_=tag;
      std::error_code ec;
      const auto written=std::filesystem::last_write_time(file,ec);
      if (!ec) {
        const auto age=std::filesystem::file_time_type::clock::now()-written;
        if (age>=decltype(age)::zero() && age<refresh)
          next_=steady_clock::now()+duration_cast<steady_clock::duration>(refresh-age);
      }
    }
  }
  if (const auto history=readTextFile(state_/"notifications-read.txt",studioNewsLimit); history) {
    std::string_view bytes=history.text;
    if (takeLine(bytes)!="FORMAT_VERSION=1") return;
    while (!bytes.empty()) {
      const auto line=takeLine(bytes);
      if ((line.starts_with("ANNOUNCEMENT=") && idValid(line.substr(13))) ||
          (line.starts_with("UPDATE=") && compareStudioVersions(line.substr(7),line.substr(7))))
        read_.emplace(line);
    }
  }
}

bool StudioNews::saveRead(const std::set<std::string,std::less<>>& entries) {
  std::error_code ec;
  if (state_.empty()) return false;
  std::filesystem::create_directories(state_,ec);
  if (ec) return false;
  std::string bytes="FORMAT_VERSION=1\n";
  for (const auto& entry : entries) bytes+=entry+"\n";
  return static_cast<bool>(writeTextFileAtomically(bytes,state_/"notifications-read.txt",studioNewsLimit));
}
bool StudioNews::markRead(std::span<const std::string> keys) {
  auto changed=read_;
  changed.insert(keys.begin(),keys.end());
  if (read_==changed) return true;
  saveFailed_=!saveRead(changed);
  if (!saveFailed_) read_=std::move(changed);
  return !saveFailed_;
}
void StudioNews::prune() {
  if (!catalog_ || !catalog_->complete) return;
  auto keep=read_;
  const auto cutoff=nowUtc()-retention;
  for (const auto& item : catalog_->entries)
    if (item.state=="WITHDRAWN" || (item.expires && *item.expires<cutoff))
      keep.erase("ANNOUNCEMENT="+item.id);
  if (keep!=read_ && saveRead(keep)) read_=std::move(keep);
}
void StudioNews::poll() {
  if (state_.empty()) return;
  if (job_.valid()) {
    if (job_.wait_for(seconds(0))!=std::future_status::ready) return;
    next_=steady_clock::now()+retry;
    try {
      auto result=job_.get();
      if (result.response.status==304 && result.response.error.empty() && catalog_ && catalog_->complete) {
        next_=steady_clock::now()+refresh;
        std::error_code ec;
        std::filesystem::last_write_time(state_/"announcements.cache",std::filesystem::file_time_type::clock::now(),ec);
        prune();
      } else if (result.catalog && acceptsNewsCatalog(catalog_ ? &*catalog_ : nullptr,*result.catalog)) {
        catalog_=std::move(result.catalog);
        if (catalog_->complete) {
          next_=steady_clock::now()+refresh;
          etag_=validTag(result.response.etag) ? std::move(result.response.etag) : "";
          std::error_code ec;
          std::filesystem::create_directories(state_,ec);
          if (!ec && writeTextFileAtomically(etag_+"\n"+result.response.body,state_/"announcements.cache",studioNewsLimit+512))
            prune();
        }
      } else if (result.catalog && result.catalog->complete && catalog_ && result.catalog->revision==catalog_->revision) {
        next_=steady_clock::now()+refresh;
      }
    } catch (const std::exception&) { /* Keep the last valid snapshot. */ }
  }
  if ((!updateHttpAvailable() && fetcher_==fetchAnnouncementCatalog) || steady_clock::now()<next_) return;
  try {
    job_=FrameRequests::run([this,tag=etag_] {
      auto response=fetcher_(studioNewsEndpoint,cancel_,studioNewsLimit,tag);
      auto catalog=response.error.empty() && response.status==200 ? parseNewsCatalog(response.body) : std::nullopt;
      return Fetch{std::move(response),std::move(catalog)};
    });
  } catch (const std::exception&) { next_=steady_clock::now()+retry; }
}
std::optional<double> StudioNews::nextDelay() const {
  if (state_.empty()) return {};
  std::optional<double> delay;
  if (!job_.valid() && (updateHttpAvailable() || fetcher_!=fetchAnnouncementCatalog))
    delay=std::max(0.001,duration<double>(next_-steady_clock::now()).count());
  if (catalog_) {
    const auto now=system_clock::now();
    const auto consider=[&](NewsTime at) {
      if (at<=now) return;
      const auto left=duration<double>(at-now).count();
      delay=std::min(delay.value_or(left),left);
    };
    for (const auto& item : catalog_->entries) {
      if (!item.state.empty()) continue;
      consider(item.published);
      if (item.expires) consider(*item.expires);
    }
  }
  return delay;
}
std::vector<const StudioAnnouncement*> StudioNews::active() const {
  std::vector<const StudioAnnouncement*> entries;
  if (catalog_) {
    const auto now=nowUtc();
    for (const auto& entry : catalog_->entries)
      if (entry.active(now,STUDIO_APP_VERSION)) entries.push_back(&entry);
  }
  return entries;
}
} // namespace ImGuiStudio
