#include "studio_code.hpp"

#include "studio_syntax_queries.hpp"
#include <tree_sitter/api.h>
#include <algorithm>
#include <array>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <set>
#include <thread>

extern "C" {
const TSLanguage* tree_sitter_c();
const TSLanguage* tree_sitter_cpp();
const TSLanguage* tree_sitter_c_sharp();
const TSLanguage* tree_sitter_rust();
const TSLanguage* tree_sitter_java();
const TSLanguage* tree_sitter_python();
}

namespace ImGuiStudio::Code {
Source::Source(uint64_t rev, std::string_view bytes, Language lang, std::string path)
  : revision(rev), text(bytes), language(lang), location(std::move(path)), lines{0} {
  for (size_t offset = text.find('\n'); offset != text.npos; offset = text.find('\n',offset+1)) {
    longestLine = std::max(longestLine,static_cast<uint32_t>(offset-lines.back()));
    lines.push_back(static_cast<uint32_t>(offset + 1));
  }
  longestLine = std::max(longestLine,static_cast<uint32_t>(text.size()-lines.back()));
}
std::string_view Source::line(size_t index) const {
  const auto end = index+1 < lines.size() ? lines[index+1]-1 : text.size();
  auto result = std::string_view(text).substr(lines[index],end-lines[index]);
  if (result.ends_with('\r')) result.remove_suffix(1);
  return result;
}
uint32_t Source::row(uint32_t offset) const {
  return static_cast<uint32_t>(std::upper_bound(lines.begin(),lines.end(),offset)-lines.begin()-1);
}

namespace {
struct Candidate { Span span; int priority; };

std::vector<Span> flatten(const std::vector<Candidate>& matches) {
  struct Event { uint32_t offset; size_t index; bool start; };
  std::vector<Event> events;
  events.reserve(2*matches.size());
  for (size_t i = 0; i < matches.size(); ++i) {
    events.push_back({matches[i].span.start,i,true});
    events.push_back({matches[i].span.end,i,false});
  }
  std::sort(events.begin(),events.end(),[](const Event& a, const Event& b) { return a.offset < b.offset; });
  std::set<std::pair<int,size_t>> active;
  std::vector<Span> out;
  uint32_t previous = 0;
  for (const auto& event : events) {
    if (event.offset > previous && !active.empty()) {
      const auto color = matches[active.rbegin()->second].span.role;
      if (!out.empty() && out.back().end == previous && out.back().role == color) out.back().end = event.offset;
      else out.push_back({previous,event.offset,color});
    }
    const auto item = std::pair{matches[event.index].priority,event.index};
    if (event.start) active.insert(item);
    else active.erase(item);
    previous = event.offset;
  }
  return out;
}

struct Grammar { const TSLanguage* language; std::string rules; };

constexpr char cPatterns[] = R"QUERY(
(preproc_include path: (_) @studio.import)
(preproc_def name: (identifier) @studio.constant)
(parameter_declaration declarator: (identifier) @variable.parameter)
(struct_specifier name: (type_identifier) @studio.declaration)
)QUERY";
constexpr char cppPatterns[] = R"QUERY(
(class_specifier name: (type_identifier) @studio.declaration)
)QUERY";
constexpr char pythonPatterns[] = R"QUERY(
(class_definition name: (identifier) @studio.declaration)
(parameters (identifier) @variable.parameter)
(typed_parameter (identifier) @variable.parameter)
)QUERY";
constexpr char rustPatterns[] = R"QUERY(
(const_item name: (identifier) @studio.constant)
(static_item name: (identifier) @studio.constant)
)QUERY";

Grammar grammar(Language language) {
  switch (language) {
    case Language::C: return {tree_sitter_c(),std::string(Queries::c)+cPatterns};
    case Language::Cpp: return {tree_sitter_cpp(),std::string(Queries::c)+"\n"+Queries::cpp+cPatterns+cppPatterns};
    case Language::CSharp: return {tree_sitter_c_sharp(),Queries::csharp};
    case Language::Rust: return {tree_sitter_rust(),std::string(Queries::rust)+rustPatterns};
    case Language::Java: return {tree_sitter_java(),Queries::java};
    case Language::Python: return {tree_sitter_python(),std::string(Queries::python)+pythonPatterns};
    default: return {};
  }
}

Role captureRole(std::string_view capture, TSNode node) {
  if (capture=="studio.import") return Role::Import;
  if (capture=="studio.constant") return Role::Constant;
  if (capture=="studio.declaration") return Role::TypeDeclaration;
  const std::string_view type(ts_node_type(node));
  if (type == "number_literal" || type == "integer_literal" || type == "float_literal") return Role::Number;
  if (capture.starts_with("comment")) return Role::Comment;
  if (capture.starts_with("string") || capture == "escape") return Role::String;
  if (capture == "number") return Role::Number;
  if (capture == "operator") return Role::Operator;
  if (capture == "module" || type == "system_lib_string") return Role::Import;
  if (capture == "keyword") {
    if (type == "import" || type == "using" || type == "from" || type == "use") return Role::Import;
    return type.starts_with('#') ? Role::Directive : Role::Keyword;
  }
  if (capture == "function.macro" && type != "identifier") return Role::Directive;
  if (capture.starts_with("function") || capture == "constructor") return Role::Function;
  if (capture.starts_with("type")) {
    const auto parent = ts_node_parent(node);
    if (!ts_node_is_null(parent)) {
      const std::string_view scope(ts_node_type(parent));
      if (scope == "class_specifier" || scope == "struct_specifier" || scope == "class_declaration" ||
          scope == "interface_declaration" || scope == "record_declaration" || scope == "struct_declaration" ||
          scope == "class_definition" || scope == "struct_item" || scope == "trait_item")
        return Role::TypeDeclaration;
    }
    return Role::Type;
  }
  if (capture.starts_with("constant")) return Role::Constant;
  if (capture == "variable.parameter") return Role::Parameter;
  if (capture.starts_with("variable") || capture.starts_with("property")) return Role::Variable;
  return Role::Text;
}

bool continuation(std::string_view text, size_t at) {
  return at < text.size() && (static_cast<unsigned char>(text[at]) & 0xc0) == 0x80;
}
TSPoint point(const Source& source, uint32_t offset) {
  const auto row = source.row(offset);
  return {row,offset-source.lines[row]};
}
void editTree(TSTree* tree, const Source& old, const Source& now) {
  const auto change = difference(old,now);
  const TSInputEdit edit{change.first,change.oldEnd,change.newEnd,point(old,change.first),
    point(old,change.oldEnd),point(now,change.newEnd)};
  ts_tree_edit(tree,&edit);
}
} // namespace

Edit difference(const Source& old, const Source& now) {
  const auto& a = old.text;
  const auto& b = now.text;
  const auto splitsLineEnding = [](std::string_view text, size_t at) {
    return at && at < text.size() && text[at-1] == '\r' && text[at] == '\n';
  };
  size_t start=0,endA=a.size(),endB=b.size();
  while (start<endA && start<endB && a[start]==b[start]) ++start;
  while (start && (continuation(a,start)||continuation(b,start)||splitsLineEnding(a,start)||splitsLineEnding(b,start)))
    --start;
  while (endA>start && endB>start && a[endA-1]==b[endB-1]) { --endA; --endB; }
  while (continuation(a,endA)||continuation(b,endB)||splitsLineEnding(a,endA)||splitsLineEnding(b,endB)) {
    ++endA; ++endB;
  }
  return {static_cast<uint32_t>(start),static_cast<uint32_t>(endA),static_cast<uint32_t>(endB)};
}

std::vector<Span> merge(const std::vector<Span>& syntax, const std::vector<Span>& semantic) {
  std::vector<Candidate> entries;
  entries.reserve(syntax.size()+semantic.size());
  for (const auto& span : syntax) {
    const bool literal = span.role == Role::Comment || span.role == Role::String ||
      span.role == Role::Directive || span.role == Role::Import || span.role == Role::Number ||
      span.role == Role::Operator || span.role == Role::Keyword || span.role == Role::Parameter;
    entries.push_back({span,literal ? 3 : 1});
  }
  for (const auto& span : semantic) entries.push_back({span,2});
  return flatten(entries);
}

struct Highlight::Worker {
  struct Job { std::shared_ptr<const Source> source; uint32_t first, last; };
  std::mutex mutex;
  std::condition_variable changed;
  std::optional<Job> pending;
  std::shared_ptr<const Tokens> published;
  uint64_t requested = 0;
  uint32_t first = 0, last = 0;
  bool stop = false;
  ReadyCallback ready;
  std::thread thread;

  explicit Worker(ReadyCallback callback) : ready(callback), thread([this] { run(); }) {}

  ~Worker() {
    { std::lock_guard lock(mutex); stop = true; }
    changed.notify_one();
    thread.join();
  }

  void run() {
    std::unique_ptr<TSParser,decltype(&ts_parser_delete)> parser(ts_parser_new(),ts_parser_delete);
    std::unique_ptr<TSTree,decltype(&ts_tree_delete)> tree(nullptr,ts_tree_delete);
    std::unique_ptr<TSQueryCursor,decltype(&ts_query_cursor_delete)> cursor(ts_query_cursor_new(),ts_query_cursor_delete);
    std::array<std::unique_ptr<TSQuery,decltype(&ts_query_delete)>,6> queries{
      {{nullptr,ts_query_delete},{nullptr,ts_query_delete},{nullptr,ts_query_delete},
       {nullptr,ts_query_delete},{nullptr,ts_query_delete},{nullptr,ts_query_delete}}};
    std::shared_ptr<const Source> parsed;
    while (true) {
      Job job;
      {
        std::unique_lock lock(mutex);
        changed.wait(lock,[&] { return stop || pending.has_value(); });
        if (stop) return;
        job = std::move(*pending);
        pending.reset();
      }
      const auto& source = *job.source;
      auto& query = queries[static_cast<size_t>(source.language)-1];
      if (!parsed || parsed->language != source.language) {
        const auto rules = grammar(source.language);
        tree.reset();
        parsed.reset();
        if (!ts_parser_set_language(parser.get(),rules.language)) continue;
        if (!query) {
          uint32_t at = 0;
          TSQueryError error{};
          query.reset(ts_query_new(rules.language,rules.rules.data(),static_cast<uint32_t>(rules.rules.size()),&at,&error));
        }
      }
      if (!query) continue;
      if (parsed != job.source) {
        if (tree && parsed->location == source.location) editTree(tree.get(),*parsed,source);
        else tree.reset();
        tree.reset(ts_parser_parse_string(parser.get(),tree.get(),source.text.data(),static_cast<uint32_t>(source.text.size())));
        parsed = job.source;
      }
      if (!tree) continue;
      ts_query_cursor_set_byte_range(cursor.get(),job.first,job.last);
      ts_query_cursor_exec(cursor.get(),query.get(),ts_tree_root_node(tree.get()));
      std::vector<Candidate> matches;
      TSQueryMatch item{};
      while (ts_query_cursor_next_match(cursor.get(),&item)) {
        uint32_t predicates = 0;
        ts_query_predicates_for_pattern(query.get(),item.pattern_index,&predicates);
        // The pinned upstream predicate patterns guess roles from letter case.
        // Use grammar context here and let the language server resolve ambiguous names.
        if (predicates) continue;
        for (uint16_t i = 0; i < item.capture_count; ++i) {
          const auto& capture = item.captures[i];
          uint32_t length = 0;
          const auto* name = ts_query_capture_name_for_id(query.get(),capture.index,&length);
          const auto role = captureRole({name,length},capture.node);
          if (role == Role::Text) continue;
          const auto lo = std::max(job.first,ts_node_start_byte(capture.node));
          const auto hi = std::min(job.last,ts_node_end_byte(capture.node));
          const int extra = role == Role::Comment || role == Role::Number || role == Role::Parameter ||
            role == Role::TypeDeclaration || role == Role::Import ? 2000 : 0;
          if (hi > lo) matches.push_back({{lo,hi,role},extra+item.pattern_index});
        }
      }
      auto spans = flatten(matches);
      auto result = std::make_shared<Tokens>(Tokens{source.revision,job.first,job.last,std::move(spans)});
      {
        std::lock_guard lock(mutex);
        if (stop || requested != source.revision || first != job.first || last != job.last) continue;
        published = std::move(result);
      }
      if (ready) ready();
    }
  }
};

Highlight::Highlight(ReadyCallback ready) : ready_(ready) {}
Highlight::~Highlight() = default;
const std::shared_ptr<const Source>& Highlight::observe(std::string_view text, Language language, std::string_view location) {
  if (!source_ || source_->text != text || source_->language != language || source_->location != location)
    source_ = std::make_shared<Source>(++revision_,text,language,std::string(location));
  return source_;
}
void Highlight::request(uint32_t first, uint32_t last) {
  if (!source_ || source_->language == Language::Text || source_->text.empty() || source_->text.size() > 512*1024) return;
  if (!worker_) worker_ = std::make_unique<Worker>(ready_);
  const auto& lines = source_->lines;
  first = std::min(first,static_cast<uint32_t>(lines.size()-1));
  last = std::min(last,static_cast<uint32_t>(lines.size()));
  const auto offset = [&](uint32_t row) {
    return row < lines.size() ? lines[row] : static_cast<uint32_t>(source_->text.size());
  };
  const auto lo = offset(first), hi = offset(last);
  std::lock_guard lock(worker_->mutex);
  if (worker_->requested == source_->revision && worker_->first <= lo && worker_->last >= hi) return;
  worker_->requested = source_->revision;
  worker_->first = offset(first > 24 ? first-24 : 0);
  worker_->last = offset(last+24);
  worker_->pending = Worker::Job{source_,worker_->first,worker_->last};
  worker_->changed.notify_one();
}
std::shared_ptr<const Tokens> Highlight::result() const {
  if (!worker_ || !source_) return {};
  std::lock_guard lock(worker_->mutex);
  if (worker_->published && worker_->published->revision == source_->revision) return worker_->published;
  return {};
}
std::shared_ptr<const Tokens> Highlight::withSemantic(std::shared_ptr<const Tokens> semantic) {
  auto syntax = result();
  if (!semantic || semantic->spans.empty() || !source_ || semantic->revision != source_->revision) return syntax;
  if (!syntax) return {};
  if (syntax != lastSyntax_ || semantic != lastSemantic_) {
    const auto first = std::lower_bound(semantic->spans.begin(),semantic->spans.end(),syntax->first,
      [](const Span& span,uint32_t offset) { return span.end <= offset; });
    std::vector<Span> visible;
    for (auto it=first; it!=semantic->spans.end() && it->start<syntax->last;++it)
      visible.push_back({std::max(it->start,syntax->first),std::min(it->end,syntax->last),it->role});
    composite_=std::make_shared<Tokens>(Tokens{syntax->revision,syntax->first,syntax->last,merge(syntax->spans,visible)});
    lastSyntax_=std::move(syntax);
    lastSemantic_=std::move(semantic);
  }
  return composite_;
}
} // namespace ImGuiStudio::Code
