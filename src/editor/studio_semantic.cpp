#include "studio_semantic.hpp"
#include "../services/studio_frame_requests.hpp"

#include "imguistudio/build/studio_process.hpp"
#include "../third_party/nlohmann/json.hpp"
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <mutex>
#include <thread>

namespace ImGuiStudio::Code {
namespace {
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
constexpr size_t maxMessage = 8*1024*1024;
constexpr size_t maxDocument = 512*1024;

std::string_view languageName(Language lang) {
  switch (lang) {
    case Language::C: return "c";
    case Language::Cpp: return "cpp";
    case Language::CSharp: return "csharp";
    case Language::Rust: return "rust";
    case Language::Java: return "java";
    case Language::Python: return "python";
    default: return {};
  }
}

std::string fileUri(const std::filesystem::path& path) {
  auto value = pathToUtf8(path);
#if defined(_WIN32)
  std::replace(value.begin(),value.end(),'\\','/');
#endif
  if (!value.starts_with('/')) value.insert(value.begin(),'/');
  std::string uri = "file://";
  constexpr char hex[] = "0123456789ABCDEF";
  for (unsigned char c : value) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
        c == '/' || c == '-' || c == '_' || c == '.' || c == '~' || c == ':') uri += static_cast<char>(c);
    else { uri += '%'; uri += hex[c>>4]; uri += hex[c&15]; }
  }
  return uri;
}

Json configuredServers(const std::filesystem::path& path) {
  std::error_code error;
  if (!path.is_absolute() || std::filesystem::file_size(path,error) > 65536 || error) return {};
  std::ifstream file(path,std::ios::binary);
  auto config = Json::parse(file,nullptr,false);
  return config.is_object() ? std::move(config) : Json{};
}

struct Settings {
  ProcessCommand command;
  Json initialization;
  Json configuration;
};

std::optional<Settings> settingsFor(const Json& config, Language lang, const std::filesystem::path& root) {
  if (!config.is_object() || !config.contains("workspaces") || !config["workspaces"].is_array() ||
      !config.contains("servers") || !config["servers"].is_object()) return {};
  const auto allowed = std::any_of(config["workspaces"].begin(),config["workspaces"].end(),[&](const auto& entry) {
    if (!entry.is_string()) return false;
    std::error_code error;
    const auto path = pathFromUtf8(entry.template get<std::string>());
    return path.is_absolute() && std::filesystem::equivalent(path,root,error);
  });
  const std::string key(languageName(lang));
  const auto& servers = config["servers"];
  if (!allowed || key.empty() || !servers.contains(key) || !servers[key].is_object()) return {};
  const auto& server = servers[key];
  if (!server.contains("executable") || !server["executable"].is_string()) return {};
  auto exe = pathFromUtf8(server["executable"].get<std::string>());
  if (!exe.is_absolute()) return {};
  auto args = server.value("arguments",Json::array());
  if (!args.is_array() || args.size() > 64 ||
      !std::all_of(args.begin(),args.end(),[](const auto& v) { return v.is_string(); })) return {};
  return Settings{{std::move(exe),root,args.get<std::vector<std::string>>()},
    server.value("initializationOptions",Json::object()),server.value("settings",Json::object())};
}

Role semanticRole(std::string_view type) {
  if (type == "class" || type == "struct" || type == "interface" || type == "enum" || type == "trait" ||
      type == "union" || type == "record" || type == "recordClass" || type == "recordStruct") return Role::TypeDeclaration;
  if (type == "type" || type == "typeParameter" || type == "builtinType" || type == "typeAlias") return Role::Type;
  if (type == "function" || type == "method" || type == "constructor" || type == "member" || type == "extensionMethod") return Role::Function;
  if (type == "macro" || type == "decorator") return Role::Directive;
  if (type == "parameter" || type == "selfKeyword") return Role::Parameter;
  if (type == "enumMember" || type == "constant") return Role::Constant;
  if (type == "property" || type == "event" || type == "variable" || type == "field") return Role::Variable;
  if (type == "namespace" || type == "module") return Role::Import;
  return Role::Text;
}
} // namespace

bool tokenOffset(const Source& source, uint32_t row, uint32_t column, PositionEncoding encoding, uint32_t& offset) {
  if (row >= source.lines.size()) return false;
  const auto line = source.line(row);
  if (column > line.size()) return false;
  size_t at = 0;
  uint32_t counter = 0;
  while (counter < column && at < line.size()) {
    const auto c = static_cast<unsigned char>(line[at]);
    const auto width = c < 128 ? 1u : c >= 0xf0 ? 4u : c >= 0xe0 ? 3u : c >= 0xc2 ? 2u : 0u;
    if (!width || at+width > line.size()) return false;
    for (size_t i=1;i<width;++i)
      if ((static_cast<unsigned char>(line[at+i]) & 0xc0) != 0x80) return false;
    counter += encoding == PositionEncoding::Utf8 ? width : encoding == PositionEncoding::Utf16 && width == 4 ? 2 : 1;
    at += width;
  }
  if (counter != column) return false;
  offset = source.lines[row]+static_cast<uint32_t>(at);
  return true;
}

namespace {
class Session {
 public:
  using Publication = std::shared_ptr<const Tokens>;
  explicit Session(const Settings& settings) : root(fileUri(settings.command.directory)), config(settings.configuration) {
    if (!process.start(settings.command,ProcessOutput::Protocol)) return;
    const Json tokenTypes = {"class","struct","interface","enum","enumMember","type","typeParameter",
      "function","method","variable","parameter","property","namespace","macro","decorator"};
    send("initialize",{{"processId",nullptr},{"rootUri",root},{"workspaceFolders",Json::array({{{"uri",root},{"name","Studio"}}})},
      {"initializationOptions",settings.initialization},{"capabilities",{
        {"general",{{"positionEncodings",{"utf-8","utf-16","utf-32"}}}},
        {"workspace",{{"configuration",true},{"workspaceFolders",true},{"semanticTokens",{{"refreshSupport",true}}}}},
        {"textDocument",{{"semanticTokens",{{"requests",{{"full",true},{"range",true}}},{"formats",{"relative"}},
          {"tokenTypes",tokenTypes},{"tokenModifiers",{"declaration","definition","readonly","static"}},
          {"multilineTokenSupport",false},{"overlappingTokenSupport",false},{"augmentsSyntaxTokens",true}}}}}
      }}},1);
    deadline = Clock::now()+15s;
  }
  bool alive() const { return process.running() && !failed; }
  void update(std::shared_ptr<const Source> source) {
    if (desired == source) return;
    desired = std::move(source);
    readyAt = Clock::now()+140ms;
    if (active) {
      send("$/cancelRequest",{{"id",active}});
      active = 0;
      requested.reset();
    }
    if (opened && (!desired || desired->location != opened->location)) closeDocument();
  }
  Publication tick() {
    if (!alive()) return {};
    const auto now = Clock::now();
    if ((!initialized || active) && now > deadline) { failed = true; return {}; }
    if (initialized && desired && now >= readyAt && (opened != desired || refresh)) {
      if (!opened) {
        uri = fileUri(pathFromUtf8(desired->location));
        send("textDocument/didOpen",{{"textDocument",{{"uri",uri},{"languageId",languageName(desired->language)},
          {"version",++version},{"text",desired->text}}}});
      } else if (opened != desired) {
        Json change = {{"text",desired->text}};
        if (incremental) {
          const auto edit=difference(*opened,*desired);
          const auto position=[&](uint32_t byte) {
            const auto row=opened->row(byte);
            const auto column=columnLength(opened->line(row).substr(0,byte-opened->lines[row]));
            return Json{{"line",row},{"character",column}};
          };
          change["range"]={{"start",position(edit.first)},{"end",position(edit.oldEnd)}};
          change["text"]=std::string_view(desired->text).substr(edit.first,edit.newEnd-edit.first);
        }
        send("textDocument/didChange",{{"textDocument",{{"uri",uri},{"version",++version}}},
          {"contentChanges",Json::array({std::move(change)})}});
      }
      opened = desired;
      refresh = false;
      if (!active && (full || range)) {
        active = ++sequence;
        requested = opened;
        Json params = {{"textDocument",{{"uri",uri}}}};
        if (!full) {
          const auto last=static_cast<uint32_t>(opened->lines.size()-1);
          params["range"]={{"start",{{"line",0},{"character",0}}},
            {"end",{{"line",last},{"character",columnLength(opened->line(last))}}}};
        }
        send(full ? "textDocument/semanticTokens/full" : "textDocument/semanticTokens/range",std::move(params),active);
        deadline = now+15s;
      }
    }
    if (!outgoing.empty()) outgoing.erase(0,process.sendInput(outgoing));
    process.poll();
    incoming += process.takeOutput();
    if (incoming.size() > maxMessage+4096) { failed = true; return {}; }
    Publication latest;
    while (auto msg = message()) {
      auto parsed = handle(*msg);
      if (parsed) latest = std::move(parsed);
    }
    return latest;
  }

 private:
  NativeProcess process;
  std::string root, uri, incoming, outgoing;
  Json config;
  std::shared_ptr<const Source> opened, requested, desired;
  Clock::time_point deadline{}, readyAt{};
  uint32_t active = 0, sequence = 1, version = 0;
  bool initialized = false, incremental = false, full = false, range = false, failed = false, refresh = false;
  PositionEncoding encoding = PositionEncoding::Utf16;
  std::vector<Role> legend;

  uint32_t columnLength(std::string_view line) const {
    if (encoding == PositionEncoding::Utf8) return static_cast<uint32_t>(line.size());
    uint32_t result = 0;
    for (unsigned char c : line)
      if ((c&0xc0)!=0x80) result += encoding==PositionEncoding::Utf16 && c>=0xf0 ? 2 : 1;
    return result;
  }
  void closeDocument() {
    send("textDocument/didClose",{{"textDocument",{{"uri",uri}}}});
    opened.reset();
  }
  void frame(const Json& json) {
    const auto body = json.dump(-1,' ',false,Json::error_handler_t::replace);
    if (outgoing.size()+body.size() > maxMessage) { failed = true; return; }
    outgoing += "Content-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;
  }
  void send(std::string_view method, Json params, uint32_t id = 0) {
    Json value{{"jsonrpc","2.0"},{"method",method},{"params",std::move(params)}};
    if (id) value["id"] = id;
    frame(value);
  }
  std::optional<Json> message() {
    const auto end = incoming.find("\r\n\r\n");
    if (end == incoming.npos) { if (incoming.size()>4096) failed=true; return {}; }
    size_t start = 0, length = 0;
    bool seen = false;
    while (start < end) {
      const auto next = incoming.find("\r\n",start);
      std::string_view header(incoming.data()+start,next-start);
      auto colon = header.find(':');
      if (colon == header.npos) { failed = true; return {}; }
      std::string name(header.substr(0,colon));
      for (auto& c:name) if (c>='A' && c<='Z') c += 'a'-'A';
      if (name == "content-length") {
        if (seen) { failed = true; return {}; }
        seen = true;
        header.remove_prefix(colon+1);
        while (!header.empty() && (header.front()==' ' || header.front()=='\t')) header.remove_prefix(1);
        const auto e = header.data()+header.size();
        auto [last,ec] = std::from_chars(header.data(),e,length);
        if (ec != std::errc{} || last != e || !length || length > maxMessage) { failed = true; return {}; }
      }
      start = next+2;
    }
    if (!seen || end > 4096) { failed = true; return {}; }
    if (incoming.size() < end+4+length) return {};
    const auto first = incoming.begin()+static_cast<std::ptrdiff_t>(end+4);
    auto msg=Json::parse(first,first+static_cast<std::ptrdiff_t>(length),nullptr,false);
    incoming.erase(0,end+4+length);
    if (!msg.is_object()) { failed = true; return {}; }
    return msg;
  }
  bool initialize(const Json& response) {
    if (!response.contains("result") || !response["result"].is_object()) return false;
    auto caps = response["result"].value("capabilities",Json::object());
    const auto enc = caps.value("positionEncoding",std::string{"utf-16"});
    if (enc == "utf-8") encoding = PositionEncoding::Utf8;
    else if (enc == "utf-32") encoding = PositionEncoding::Utf32;
    else if (enc != "utf-16") return false;
    const auto sync = caps.value("textDocumentSync",Json{});
    if (sync.is_number_integer()) incremental = sync == 2;
    else if (sync.is_object()) incremental = sync.value("change",0) == 2;
    const auto provider = caps.value("semanticTokensProvider",Json{});
    if (!provider.is_object()) return false;
    const auto kinds = provider.value("legend",Json::object()).value("tokenTypes",Json::array());
    if (!kinds.is_array() || kinds.size() > 256) return false;
    for (const auto& kind : kinds) {
      if (!kind.is_string()) return false;
      legend.push_back(semanticRole(kind.get<std::string>()));
    }
    const auto fullCapability = provider.value("full",Json{});
    const auto rangeCapability = provider.value("range",Json{});
    full = fullCapability == true || fullCapability.is_object();
    range = rangeCapability == true || rangeCapability.is_object();
    if ((!full && !range) || legend.empty()) return false;
    send("initialized",Json::object());
    send("workspace/didChangeConfiguration",{{"settings",config}});
    return true;
  }
  Publication handle(const Json& value) {
    if (value.contains("method") && value["method"].is_string()) {
      const auto method = value["method"].get<std::string>();
      if (method == "workspace/semanticTokens/refresh") refresh = true;
      if (value.contains("id")) {
        Json response{{"jsonrpc","2.0"},{"id",value["id"]}};
        if (method == "workspace/semanticTokens/refresh" || method == "window/workDoneProgress/create")
          response["result"] = nullptr;
        else if (method=="workspace/workspaceFolders") response["result"] = Json::array({{{"uri",root},{"name","Studio"}}});
        else if (method == "workspace/configuration") {
          const auto entries=value.value("params",Json::object()).value("items",Json::array());
          Json configs=Json::array();
          for (const auto& item:entries) {
            if (configs.size()>=256) break;
            const auto section=item.is_object()?item.value("section",std::string{}):std::string{};
            configs.push_back(config.is_object() && config.contains(section) ? config[section] : Json{});
          }
          response["result"]=std::move(configs);
        } else response["error"]={{"code",-32601},{"message","Unsupported server request"}};
        frame(response);
      }
      return {};
    }
    if (!value.contains("id") || !value["id"].is_number_unsigned()) return {};
    const auto id=value["id"].get<uint64_t>();
    if (id==1 && !initialized) { initialized=initialize(value); failed=!initialized; return {}; }
    if (id!=active || !requested) return {};
    active=0;
    auto source=std::move(requested);
    if (desired!=source) return {};
    const auto data=value.value("result",Json{});
    const auto list=data.is_object()?data.value("data",Json{}):Json{};
    if (!list.is_array() || list.size()%5 || list.size()>5*262144) return {};
    auto tokens=std::make_shared<Tokens>();
    tokens->revision=source->revision;
    tokens->last=static_cast<uint32_t>(source->text.size());
    uint64_t row=0, column=0;
    for (size_t i=0;i<list.size();i+=5) {
      uint32_t fields[5]{};
      for (size_t j=0;j<5;++j) {
        if (!list[i+j].is_number_unsigned() || list[i+j].get<uint64_t>()>UINT32_MAX) return {};
        fields[j]=list[i+j].get<uint32_t>();
      }
      if (fields[0]) { row+=fields[0]; column=0; }
      column+=fields[1];
      if (row>=source->lines.size() || column+fields[2]>UINT32_MAX || fields[3]>=legend.size()) return {};
      const auto role=legend[fields[3]];
      if (role==Role::Text || !fields[2]) continue;
      uint32_t lo=0,hi=0;
      if (!tokenOffset(*source,static_cast<uint32_t>(row),static_cast<uint32_t>(column),encoding,lo) ||
          !tokenOffset(*source,static_cast<uint32_t>(row),static_cast<uint32_t>(column+fields[2]),encoding,hi) ||
          (!tokens->spans.empty()&&lo<tokens->spans.back().end)) return {};
      tokens->spans.push_back({lo,hi,role});
    }
    return tokens;
  }
};
} // namespace

struct Semantic::Worker {
  std::filesystem::path configPath;
  std::mutex mutex;
  std::condition_variable changed;
  bool stop = false;
  std::shared_ptr<const Source> source, publishedSource;
  std::filesystem::path root;
  std::shared_ptr<const Tokens> published;
  std::thread thread;
  explicit Worker(std::filesystem::path path) : configPath(std::move(path)),thread([this] { run(); }) {}
  ~Worker() {
    { std::lock_guard lock(mutex); stop = true; }
    changed.notify_one();
    thread.join();
  }

  void run() {
    std::unique_ptr<Session> session;
    std::shared_ptr<const Source> previous;
    std::filesystem::path working;
    const auto file=configuredServers(configPath);
    while (true) {
      std::shared_ptr<const Source> current;
      std::filesystem::path workspace;
      {
        std::unique_lock lock(mutex);
        auto ready=[&] { return stop||source!=previous||root!=working; };
        if (session) changed.wait_for(lock,8ms,ready);
        else changed.wait(lock,ready);
        if (stop) return;
        current=source;
        workspace=root;
      }
      if (!current || !previous || current->language!=previous->language || workspace!=working) session.reset();
      try {
        if (current && (current!=previous || workspace!=working)) {
          if (!session) {
            if (auto settings=settingsFor(file,current->language,workspace))
              session=std::make_unique<Session>(*settings);
          }
          if (session) session->update(current);
        }
        if (session) {
          if (auto result=session->tick()) {
            {
              std::lock_guard lock(mutex);
              if (stop || source!=current || result->revision!=current->revision) continue;
              publishedSource=current;
              published=std::move(result);
            }
            FrameRequests::redraw();
          }
          if (!session->alive()) session.reset();
        }
      } catch (const std::exception&) { session.reset(); }
      previous=std::move(current);
      working=std::move(workspace);
    }
  }
};

Semantic::Semantic() = default;
Semantic::~Semantic() = default;
void Semantic::observe(const std::shared_ptr<const Source>& source, const std::filesystem::path& workspace) {
  if (!source || source->location.empty() || workspace.empty() ||
      source->language==Language::Text || source->text.size()>maxDocument) { clear(); return; }
  if (!worker_) {
    const auto* path=std::getenv("IMGUI_STUDIO_LSP_CONFIG");
    if (!path || !*path) return;
    worker_=std::make_unique<Worker>(pathFromUtf8(path));
  }
  {
    std::lock_guard lock(worker_->mutex);
    if (worker_->source==source && worker_->root==workspace) return;
    worker_->source=source;
    worker_->root=workspace;
    worker_->published.reset();
    worker_->publishedSource.reset();
  }
  worker_->changed.notify_one();
}
void Semantic::clear() {
  if (!worker_) return;
  {
    std::lock_guard lock(worker_->mutex);
    if (!worker_->source) return;
    worker_->source.reset();
    worker_->root.clear();
    worker_->published.reset();
    worker_->publishedSource.reset();
  }
  worker_->changed.notify_one();
}
std::shared_ptr<const Tokens> Semantic::result(const Source& source) const {
  if (!worker_) return {};
  std::lock_guard lock(worker_->mutex);
  return worker_->publishedSource.get()==&source ? worker_->published : nullptr;
}
} // namespace ImGuiStudio::Code
