#include "studio_ui.hpp"

namespace ImGuiStudio {

void StudioApp::renderUpdates() {
  using Status = StudioUpdates::Status;
  ImGui::SetNextWindowSize(ImVec2(470, 430), ImGuiCond_FirstUseEver);
  if (ImGui::Begin(label(StudioText::StudioUpdatesTitle).c_str(), &showUpdates_, ImGuiWindowFlags_NoCollapse)) {
    ImGui::Text("%s  %s", tr(StudioText::UpdateCurrentVersion), STUDIO_APP_VERSION);
    const auto availableWidth = ImGui::GetContentRegionAvail().x;
    ImGui::BeginDisabled(updates_.busy() || !updateHttpAvailable());
    auto preferences = updates_.preferences();
    bool changed = ImGui::Checkbox(label(StudioText::UpdateOnStartup, availableWidth).c_str(), &preferences.checkOnStartup);
    changed |= ImGui::Checkbox(label(StudioText::UpdateIncludePreviews, availableWidth).c_str(), &preferences.includePreviews);
    if (changed) {
      updatesError_.reset();
      if (!updates_.savePreferences(preferences)) updatesError_ = StudioText::UpdateSettingsFailed;
    }
    if (ImGui::Button(label(StudioText::UpdateCheck, availableWidth).c_str())) {
      updatesError_.reset();
      updates_.check();
    }
    ImGui::EndDisabled();
    if (updates_.busy()) {
      ImGui::SameLine();
      if (ImGui::Button(label(StudioText::Cancel).c_str())) updates_.cancel();
    }
    if (!updateHttpAvailable()) ImGui::TextWrapped("%s", tr(StudioText::UpdateNetworkUnavailable));
    if (updatesError_) ImGui::TextWrapped("%s", tr(*updatesError_));

    std::optional<StudioText> statusText;
    switch (updates_.status()) {
      case Status::Checking: statusText = StudioText::UpdateChecking; break;
      case Status::Current: statusText = StudioText::UpdateUpToDate; break;
      case Status::Downloading: statusText = StudioText::UpdateDownloading; break;
      case Status::Downloaded: statusText = StudioText::UpdateDownloaded; break;
      case Status::CheckFailed: statusText = StudioText::UpdateCheckFailed; break;
      case Status::DownloadFailed: statusText = StudioText::UpdateDownloadFailed; break;
      case Status::ChecksumMismatch: statusText = StudioText::UpdateChecksumMismatch; break;
      case Status::SaveFailed: statusText = StudioText::UpdateSaveFailed; break;
      default: break;
    }
    if (statusText) ImGui::TextWrapped("%s", tr(*statusText));

    if (const auto& release = updates_.release()) {
      ImGui::Separator();
      ImGui::Text("%s  %s", tr(StudioText::UpdateNewVersion), release->version.c_str());
      if (release->preview) ImGui::TextDisabled("%s", tr(StudioText::UpdatePreview));
      ImGui::TextLinkOpenURL(label(StudioText::UpdateViewRelease, availableWidth).c_str(), release->page.c_str());
      if (!release->assetUrl.empty() && updates_.status() != Status::Downloaded) {
        ImGui::BeginDisabled(updates_.busy());
        if (ImGui::Button(label(StudioText::UpdateDownload, availableWidth).c_str())) {
          updatesError_.reset();
          updates_.download();
        }
        ImGui::EndDisabled();
      }
      if (!updates_.installer().empty() &&
          ImGui::Button(label(StudioText::UpdateOpenFolder, availableWidth).c_str())) {
        updatesError_.reset();
        if (!updates_.showDownloadFolder()) updatesError_ = StudioText::UpdateFolderFailed;
      }
      if (!release->notes.empty()) {
        ImGui::SeparatorText(tr(StudioText::UpdateReleaseNotes));
        if (ImGui::BeginChild("##UpdateNotes")) ImGui::TextWrapped("%s", release->notes.c_str());
        ImGui::EndChild();
      }
    } else {
      ImGui::TextLinkOpenURL(label(StudioText::UpdateViewRelease, availableWidth).c_str(), studioReleasesPage);
    }
  }
  ImGui::End();
}

} // namespace ImGuiStudio
