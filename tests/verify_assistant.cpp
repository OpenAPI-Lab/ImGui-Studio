#include "services/studio_assistant_http.hpp"
#include "imguistudio/services/studio_assistant_proposal.hpp"
#include "services/studio_assistant_panel.hpp"
#include "services/studio_assistant_vault.hpp"
#include "imgui.h"
#include "studio_pointer_test.hpp"
#include <cassert>
#include <chrono>
#include <future>
#include <iostream>
#include <thread>

using namespace ImGuiStudio;

static void verifyPanelRoundtrip(const std::string& endpoint) {
  ImGui::CreateContext();
  auto& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = {1280,800};
  io.DeltaTime = 1.f / 60.f;
  unsigned char* pixels = nullptr;
  int width = 0, height = 0;
  io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
  {
    StudioAssistantPanel panel;
    auto project = createDefaultProject("Assistant review");
    const auto original = projectToJson(project);
    bool open = true;
    DocumentEditResult edit;
    const ImVec4 dock{24.f,40.f,560.f,700.f};
    const auto frame = [&] {
      ImGui::NewFrame();
      auto next = panel.render(project,{},TargetLanguage::Cpp,open,false,nullptr,dock);
      if (next.project || !next.error.empty()) edit = std::move(next);
      ImGui::Render();
    };
    frame(); frame();
    auto* window = ImGui::FindWindowByName("###AssistantPanel");
    assert(window && window->Active);
    assert(panel.floating() && (window->Flags & ImGuiWindowFlags_NoMove) == 0);
    const auto child = [&](const char* name) -> ImGuiWindow* {
      for (auto* candidate : GImGui->Windows)
        if (candidate->Active && candidate->RootWindow == window &&
            std::string_view(candidate->Name).find(name) != std::string_view::npos)
          return candidate;
      return nullptr;
    };
    const auto popup = [] {
      assert(GImGui->OpenPopupStack.Size == 1 && GImGui->OpenPopupStack[0].Window);
      return GImGui->OpenPopupStack[0].Window;
    };
    const auto setDock = [&](const char* action) {
      auto* header = child("##AssistantHeader");
      assert(header);
      StudioPointerTest::click(header->GetID("##AssistantCommands"),frame);
      StudioPointerTest::click(popup()->GetID(action),frame);
    };
    setDock("###AssistantDock");
    assert(!panel.floating() && window->Pos.x == dock.x && window->Size.x == dock.z);
    setDock("###AssistantFloat");
    assert(panel.floating() && !(window->Flags & ImGuiWindowFlags_NoMove));
    const auto click = [&](const char* name) { StudioPointerTest::click(window->GetID(name),frame); };
    const auto type = [&](const char* name, const std::string& value) {
      click(name);
      io.AddInputCharactersUTF8(value.c_str());
      frame(); frame();
    };
    auto* summary = child("##AssistantConnectionSummary");
    assert(summary);
    StudioPointerTest::click(summary->GetID("##AssistantConnectionSettings"),frame);
    StudioPointerTest::click(popup()->GetID("###BaseUrl"),frame);
    io.AddInputCharactersUTF8(endpoint.c_str()); frame(); frame();
    assert(std::string_view(GImGui->InputTextState.TextA.Data) == endpoint);
    StudioPointerTest::click(popup()->GetID("###Model"),frame);
    io.AddInputCharactersUTF8("fixture"); frame(); frame();
    assert(std::string_view(GImGui->InputTextState.TextA.Data) == "fixture");
    io.AddKeyEvent(ImGuiKey_Enter,true); frame();
    io.AddKeyEvent(ImGuiKey_Enter,false); frame();
    StudioPointerTest::click(popup()->GetID("###CloseMessage"),frame);
    assert(GImGui->OpenPopupStack.Size == 0);
    frame();
    type("###AssistantCompose","Create a window using the test schema");
    click("###Send");
    assert(panel.busy());
    const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while (panel.busy() && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      panel.poll();
    }
    assert(!panel.busy());
    frame(); frame();
    assert(!edit && projectToJson(project) == original);
    assert(child("##ProposalSummary") && !child("##PropuestaIA"));
    auto* card = child("##AssistantProposalCard");
    assert(card);
    StudioPointerTest::click(card->GetID("###AssistantProposalData"),frame);
    assert(child("##PropuestaIA"));
    StudioPointerTest::click(card->GetID("###AssistantProposalData"),frame);
    StudioPointerTest::click(card->GetID("###AddToDesign"),frame);
    assert(edit && edit.project->nodes.size() == project.nodes.size()+1 && projectToJson(project) == original);
  }
  ImGui::DestroyContext();
  std::cout << "Assistant panel connection, send, review and explicit apply verified.\n";
}

int main(int argc, char** argv) {
  if (argc == 2 && std::string_view(argv[1]) == "--vault-test") {
    if (!assistantVaultAvailable()) return 1;
    const auto endpoint = "https://verification.invalid/" + nextId("assistant_vault_test");
    AssistantConnection probe{AssistantProvider::OpenAI,endpoint,{},"synthetic-probe"};
    if (loadAssistantKey(probe).error.empty()) return 1;
    if (const auto error = storeAssistantKey(probe); !error.empty()) {
      std::cerr << error << '\n';
      return 1;
    }
    const auto loaded = loadAssistantKey(probe);
    const auto other = loadAssistantKey({AssistantProvider::OpenAI,endpoint + "/other",{},{}});
    auto replacement = probe;
    replacement.key = "synthetic-replacement";
    const auto updateError = storeAssistantKey(replacement);
    const auto updated = loadAssistantKey(probe);
    AssistantVaultCancellation cancellation;
    const bool cancellable = cancellation.nativeHandle() != nullptr;
    AssistantVaultResult cancelled;
    if (cancellable) {
      cancellation.cancel();
      cancelled = loadAssistantKey(probe, &cancellation);
    }
    const auto removed = deleteAssistantKey(probe);
    const auto missing = loadAssistantKey(probe);
    if (!removed.empty()) { std::cerr << removed << '\n'; return 1; }
    assert(loaded.error.empty() && loaded.key == probe.key);
    assert(updateError.empty() && updated.error.empty() && updated.key == replacement.key);
    assert(!other.error.empty() && !missing.error.empty());
    assert(!cancellable || !cancelled.error.empty());
    std::cout << "System credential vault write, read, replacement, endpoint isolation and cleanup verified.\n";
    return 0;
  }
  if (argc == 1) {
    AssistantConnection invalid{AssistantProvider::OpenAI,"http://example.invalid","test","mock-key"};
    const auto rejects = [](const AssistantConnection& connection) {
      try { makeAssistantRequest(connection, true); }
      catch (const std::runtime_error&) { return true; }
      return false;
    };
    assert(rejects(invalid));
    invalid.endpoint = "https://name:password@example.invalid";
    assert(rejects(invalid));
    invalid.endpoint = "https://example.invalid/path?token=value";
    assert(rejects(invalid));
    invalid.endpoint.clear();
    invalid.key = "a\r\nInjected: b";
    assert(rejects(invalid));
    const auto defaults = makeAssistantRequest({AssistantProvider::Ollama,{}, {}, {}}, true);
    assert(defaults.url == "http://localhost:11434/api/tags" && defaults.body.empty());
    const auto target = assistantCredentialTarget({AssistantProvider::OpenAI, "https://example.invalid/Team", {}, {}});
    assert(target == assistantCredentialTarget({AssistantProvider::OpenAI, "https://example.invalid/Team/v1/", "other-model", {}}));
    assert(target != assistantCredentialTarget({AssistantProvider::OpenAI, "https://example.invalid/team", {}, {}}));
    assert(target != assistantCredentialTarget({AssistantProvider::LmStudio, "https://example.invalid/Team", {}, {}}));
    if (!assistantHttpAvailable()) {
      std::atomic<bool> cancelled{false};
      assert(!sendAssistantHttp(defaults, cancelled).error.empty());
    }
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 800);
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    {
      StudioAssistantPanel panel;
      const auto project = createDefaultProject("Panel");
      const auto snapshot = projectToJson(project);
      bool open = true;
      ImGui::NewFrame();
      const auto edit = panel.render(project, {}, TargetLanguage::Cpp, open, false);
      ImGui::Render();
      assert(!edit && open && projectToJson(project) == snapshot);
    }
    ImGui::DestroyContext();
    std::cout << "Assistant endpoint and credential handling verified.\n";
    return 0;
  }

  assert(argc == 2 && assistantHttpAvailable());
  const std::string server = argv[1];
  const std::vector<AssistantTurn> turns = {{false,"Primero"},{true,"Respuesta"},{false,"Consulta final"}};
  std::atomic<bool> cancel{false};
  for (const auto& provider : kAssistantProviders) {
    AssistantConnection connection{provider.id,server + "/" + provider.key,"fixture","mock-key"};
    if (provider.id == AssistantProvider::LmStudio) connection.endpoint += "/v1/";
    const auto found = sendAssistantHttp(makeAssistantRequest(connection,true), cancel);
    assert(found.error.empty());
    assert(assistantModels(provider.id,Json::parse(found.body)) == std::vector<std::string>{"fixture"});
    const auto result = sendAssistantHttp(makeAssistantRequest(connection,false,turns,"Instruccion"), cancel);
    assert(result.error.empty());
    const auto text = assistantText(provider.id,Json::parse(result.body));
    const auto proposal = readAssistantProposal(text);
    assert(proposal.error.empty() && proposal.windows.size() == 1);
    auto project = createDefaultProject("Test");
    const auto before = projectToJson(project);
    const auto applied = applyAssistantProposal(project,proposal,before);
    assert(applied && applied.project->nodes.size() == project.nodes.size() + 1);
    assert(projectToJson(project) == before);
    std::cout << provider.label << " models, chat and proposal verified.\n";
  }
  verifyPanelRoundtrip(server + "/panel-ollama");
  const auto endpoint = [&](const char* path) {
    return makeAssistantRequest({AssistantProvider::OpenAI,server + "/" + path,"fixture","mock-key"},true);
  };
  const auto denied = sendAssistantHttp(endpoint("denied"),cancel);
  assert(denied.body.empty() && denied.error.find("401") != std::string::npos);
  const auto redirect = sendAssistantHttp(endpoint("redirect"),cancel);
  assert(redirect.body.empty() && redirect.error.find("307") != std::string::npos);
  const auto large = sendAssistantHttp(endpoint("large"),cancel);
  assert(large.body.empty() && large.error.find("tamano") != std::string::npos);
  const auto slow = endpoint("slow");
  auto pending = std::async(std::launch::async,[&] { return sendAssistantHttp(slow,cancel); });
  std::this_thread::sleep_for(std::chrono::milliseconds(180));
  cancel.store(true);
  assert(pending.wait_for(std::chrono::seconds(4)) == std::future_status::ready);
  assert(pending.get().error == "Consulta cancelada.");
  std::cout << "Assistant HTTP errors, redirects, response limit and cancellation verified.\n";
}
