#include "studio_ui.hpp"
#include "studio_secondary.hpp"

namespace ImGuiStudio {

void StudioApp::openUpdates() {
  showUpdates_=true;
  updatesFocus_=true;
  FrameRequests::redraw();
}

void StudioApp::renderUpdates() {
  using Status = StudioUpdates::Status;
  if (std::exchange(updatesFocus_,false)) ImGui::SetNextWindowFocus();
  SecondaryWindow window(label(StudioText::StudioUpdatesTitle).c_str(), showUpdates_, {740,628}, appearance_);
  if (window) {
    secondaryHeading<true>(tr(StudioText::StudioUpdatesTitle),StudioGlyph::Download,appearance_);
    if (beginSecondaryCardGroup("##InstalledVersion",88,appearance_)) {
      secondarySectionTitle(tr(StudioText::UpdateCurrentVersion),StudioGlyph::Panel);
      ImGui::TextUnformatted("ImGui Studio " STUDIO_APP_VERSION);
    }
    ImGui::EndChild();
    const auto availableWidth = ImGui::GetContentRegionAvail().x;
    if (beginSecondaryCardGroup("##UpdateChannel",133,appearance_)) {
    secondarySectionTitle(tr(StudioText::UpdateChannel),StudioGlyph::Settings);
    ImGui::BeginDisabled(updates_.busy() || !updateHttpAvailable());
    auto preferences = updates_.preferences();
    ImGui::TextDisabled("%s",tr(preferences.includePreviews ? StudioText::UpdateIncludePreviews : StudioText::UpdateChannelStable));
    bool changed = studioCheckbox(label(StudioText::UpdateOnStartup, availableWidth).c_str(), &preferences.checkOnStartup);
    changed |= studioCheckbox(label(StudioText::UpdateIncludePreviews, availableWidth).c_str(), &preferences.includePreviews);
    if (changed) {
      updatesError_.reset();
      if (!updates_.savePreferences(preferences)) updatesError_ = StudioText::UpdateSettingsFailed;
    }
    ImGui::EndDisabled();
    }
    ImGui::EndChild();
    if (beginSecondaryCardGroup("##UpdateStatus",updates_.release() ? 270.f : 149.f,appearance_)) {
    secondarySectionTitle(tr(StudioText::UpdateStatusLabel),StudioGlyph::DiagnosticInfo);
    ImGui::BeginDisabled(updates_.busy() || !updateHttpAvailable());
    if (secondaryAction(label(StudioText::UpdateCheck, availableWidth).c_str(),StudioGlyph::Refresh)) {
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
    else if (!updates_.release() && updateHttpAvailable()) ImGui::TextWrapped("%s",tr(StudioText::UpdateNotChecked));

    if (const auto& release = updates_.release()) {
      ImGui::Separator();
      ImGui::Text("%s  %s", tr(StudioText::UpdateNewVersion), release->version.c_str());
      if (release->preview) ImGui::TextDisabled("%s", tr(StudioText::UpdatePreview));
      if (updates_.status()==Status::Downloading && release->assetSize) {
        const auto received=std::min(updates_.downloadedBytes(),release->assetSize);
        char sizes[80];
        std::snprintf(sizes,sizeof(sizes),"%.1f / %.1f MiB",received/1048576.0,release->assetSize/1048576.0);
        ImGui::ProgressBar(static_cast<float>(received)/static_cast<float>(release->assetSize),{-1,18},sizes);
      }
      ImGui::TextLinkOpenURL(label(StudioText::UpdateReleaseNotes, availableWidth).c_str(), release->page.c_str());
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
    } else {
      ImGui::TextLinkOpenURL(label(StudioText::UpdateReleaseNotes, availableWidth).c_str(), studioReleasesPage);
    }
    }
    ImGui::EndChild();
    if (const auto& release=updates_.release(); release && !release->notes.empty()) {
      if (beginSecondaryCardGroup("##UpdateNotes",175,appearance_)) {
        secondarySectionTitle(tr(StudioText::UpdateReleaseNotes),StudioGlyph::FileText);
        ImGui::TextWrapped("%s",release->notes.c_str());
      }
      ImGui::EndChild();
    }
  }
}

} // namespace ImGuiStudio
