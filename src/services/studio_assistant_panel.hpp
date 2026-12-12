#pragma once

#include "studio_assistant_http.hpp"
#include "imguistudio/services/studio_assistant_proposal.hpp"
#include "imguistudio/localization/studio_locale.hpp"
#include "studio_assistant_vault.hpp"
#include "imguistudio/export/studio_codegen_native.hpp"
#include <array>
#include <functional>
#include "imgui.h"
#include "studio_frame_requests.hpp"

namespace ImGuiStudio {

struct EditorAppearance;

class StudioAssistantPanel {
 public:
  ~StudioAssistantPanel() { cancel_.store(true); vaultCancellation_.cancel(); }
  void resetConversation();
  void poll();
  bool floating() const { return floating_; }
  bool busy() const { return pending_.valid() || pendingVault_.valid(); }
  using ProposalPreview = std::function<void(const ImGuiNode&, ImVec2)>;
  DocumentEditResult render(const StudioProject& project, const std::string& selected,
                            TargetLanguage language, bool& open, bool persistenceEnabled,
                            const EditorAppearance* appearance = nullptr, std::optional<ImVec4> dock = {},
                            const ProposalPreview& drawPreview = {});
 private:
  enum class VaultAction { Load, Store, Remove };
  struct Preference { std::string endpoint, model; };
  std::array<Preference, std::size(kAssistantProviders)> preferences_;
  AssistantProvider provider_ = AssistantProvider::Ollama;
  bool floating_ = true, wasDocked_ = false, focusAfterApply_ = false;
  std::optional<ImVec4> floatingBounds_;
  bool expandedPreview_ = false;
  bool loaded_ = false, listing_ = false;
  std::optional<bool> connected_;
  bool followConversation_ = true, scrollConversation_ = false;
  std::optional<StudioText> status_;
  void setStatus(StudioText status);
  void setNotice(std::string message);
  std::atomic<bool> cancel_{false};
  FrameRequests::Job<AssistantHttpResult> pending_;
  AssistantVaultCancellation vaultCancellation_;
  FrameRequests::Job<AssistantVaultResult> pendingVault_;
  VaultAction vaultAction_ = VaultAction::Load;
  std::string prompt_, key_, notice_, proposalJson_;
  std::vector<AssistantTurn> turns_;
  std::vector<std::string> models_;
  AssistantProposal proposal_;
  Json reviewed_;
  void loadSettings();
  void saveSettings(bool placementOnly = false);
  void startVaultAction(VaultAction action, const Preference& prefs);
  void start(const StudioProject& project, const std::string& selected, TargetLanguage language, bool models);
};

} // namespace ImGuiStudio
