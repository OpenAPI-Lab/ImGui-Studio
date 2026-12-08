#include "editor/studio_code.hpp"
#include "editor/studio_semantic.hpp"
#include "services/studio_frame_requests.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <semaphore>
#include <thread>

using namespace ImGuiStudio::Code;
using namespace std::chrono_literals;

namespace {
std::binary_semaphore syntaxReady{0};
}

std::shared_ptr<const Tokens> waitSyntax(Highlight& highlight) {
  for (int i=0;i<300;++i) {
    if (auto tokens=highlight.result()) return tokens;
    std::this_thread::sleep_for(5ms);
  }
  return {};
}

bool covers(const Tokens& tokens, uint32_t offset, Role role) {
  return std::any_of(tokens.spans.begin(),tokens.spans.end(),[&](const Span& span) {
    return span.start <= offset && offset < span.end && span.role == role;
  });
}

int main() {
  {
    ImGuiStudio::FrameRequests::wakeCallback.store([] { syntaxReady.release(); });
    auto job = ImGuiStudio::FrameRequests::run([] { return 42; });
    if (!syntaxReady.try_acquire_for(2s) || job.wait_for(0s) != std::future_status::ready ||
        job.get() != 42) {
      std::fputs("A background result was not ready when the editor was woken.\n", stderr);
      return 1;
    }
    ImGuiStudio::FrameRequests::wakeCallback.store(nullptr);
  }
  {
    Highlight highlight([] { syntaxReady.release(); });
    const auto source = highlight.observe("int sample = 42;", Language::Cpp);
    highlight.request(0, 1);
    if (!syntaxReady.try_acquire_for(2s)) {
      std::fputs("Syntax worker did not signal publication.\n", stderr);
      return 1;
    }
    const auto tokens = highlight.result();
    if (!tokens || tokens->revision != source->revision || !covers(*tokens, 13, Role::Number)) {
      std::fputs("Syntax worker signaled before the requested tokens were available.\n", stderr);
      return 1;
    }
  }

  const Source unicode(1,"x\xF0\x9F\x98\x80z\r\nfoo",Language::Cpp,{});
  uint32_t offset=0;
  assert(tokenOffset(unicode,0,3,PositionEncoding::Utf16,offset) && offset==5);
  assert(tokenOffset(unicode,0,2,PositionEncoding::Utf32,offset) && offset==5);
  assert(tokenOffset(unicode,0,5,PositionEncoding::Utf8,offset) && offset==5);
  assert(!tokenOffset(unicode,0,2,PositionEncoding::Utf16,offset));
  assert(!tokenOffset(unicode,0,2,PositionEncoding::Utf8,offset));
  assert(tokenOffset(unicode,1,0,PositionEncoding::Utf16,offset) && offset==8);

  const Source before(1,"first\r\nsecond\r\n",Language::Cpp,{});
  const Source after(2,"first\nsecond\r\n",Language::Cpp,{});
  const auto change=difference(before,after);
  assert(change.first==5 && change.oldEnd==7 && change.newEnd==6);
  assert(merge({{0,3,Role::Parameter}},{{0,3,Role::Variable}}).front().role==Role::Parameter);

  const auto layers=merge({{0,5,Role::Comment},{6,8,Role::Variable}},{{1,3,Role::Function},{6,8,Role::Parameter}});
  assert(layers.size()==2 && layers[0].role==Role::Comment && layers[1].role==Role::Parameter);

  const struct Example { Language language; const char* text; } examples[] = {
    {Language::C,"#include <stdio.h>\nint compute(int value) { /* token */ return value + 42; }\n"},
    {Language::Cpp,"#include <string>\nclass Sample { int compute(int value) { /* token */ return value + 42; } };\n"},
    {Language::CSharp,"class Sample { int Compute(int value) { /* token */ return value + 42; } }\n"},
    {Language::Java,"class Sample { int compute(int value) { /* token */ return value + 42; } }\n"},
    {Language::Rust,"fn compute(value: i32) -> i32 { /* token */ value + 42 }\n"},
    {Language::Python,"def compute(value: int):\n    # token\n    return value + 42\n"}
  };
  Highlight highlight;
  for (const auto& example:examples) {
    std::string text=example.text;
    auto source=highlight.observe(text,example.language);
    highlight.request(0,static_cast<uint32_t>(source->lines.size()));
    const auto first=waitSyntax(highlight);
    assert(first && first->revision==source->revision);
    const auto comment=static_cast<uint32_t>(text.find("token"));
    const auto number=static_cast<uint32_t>(text.find("42"));
    assert(covers(*first,comment,Role::Comment));
    assert(covers(*first,number,Role::Number));
    text.replace(number,2,"\"blue\"");
    source=highlight.observe(text,example.language);
    assert(!highlight.result());
    highlight.request(0,static_cast<uint32_t>(source->lines.size()));
    const auto edited=waitSyntax(highlight);
    assert(edited && edited->revision==source->revision);
    assert(covers(*edited,number+1,Role::String));
  }
  std::puts("Six grammars, revision invalidation, UTF encodings and semantic precedence passed.");
}
