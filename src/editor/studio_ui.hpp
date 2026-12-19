#pragma once

#include "imguistudio/export/studio_codegen.hpp"
#include "imguistudio/export/studio_cpp_export.hpp"
#include "imguistudio/build/studio_build.hpp"
#include "imguistudio/build/studio_build_profiles.hpp"
#include "imguistudio/project/studio_snapshots.hpp"
#include "imguistudio/project/studio_types.hpp"
#include "imguistudio/project/studio_project_io.hpp"
#include "imguistudio/project/isfs_studio.hpp"
#include "imguistudio/project/studio_project_fonts.hpp"
#include "imguistudio/localization/studio_locale.hpp"
#include "imguistudio/widgets/studio_widget_library.hpp"
#include "imguistudio/project/studio_session_store.hpp"
#include "studio_preview.hpp"
#include "studio_canvas.hpp"
#include "studio_semantic.hpp"
#include "studio_editor_appearance.hpp"
#include "studio_editor_layout.hpp"
#include "studio_project_file_picker.hpp"
#ifdef STUDIO_ISEP_LOCAL
#include "reload.hpp"
#endif
#include "services/studio_assistant_panel.hpp"
#include "services/studio_extensions.hpp"
#include "services/studio_marketplace.hpp"
#include "services/studio_updates.hpp"
#include "services/studio_news.hpp"

#include <set>
#include <string>
#include <vector>

namespace ImGuiStudio {
#ifdef STUDIO_ISEP_LOCAL
namespace Isep { struct MarketplaceStage; struct GeneratorBuild; }
#endif

class StudioApp {
 public:
  explicit StudioApp(bool persistenceEnabled = true, std::optional<StudioProject> initialProject = std::nullopt,
                     NativeImageCache* images = nullptr, Code::Highlight::ReadyCallback generatedCodeReady = nullptr);
  void renderFrame();
#ifdef STUDIO_ISEP_LOCAL
  void afterIsepPresent(bool presented, uint64_t submitted, uint64_t completed);
#endif
  void renderNativeSettings(StudioWindowChrome* chrome=nullptr, NativeImageCache* images=nullptr);
  void openNativeSettings(int section = -1);
  bool nativeSettingsOpen() const { return settingsDraft_.has_value(); }
  std::string nativeSettingsTitle() const { return std::string("ImGui Studio — ") + locale_.text(StudioText::WelcomeSettings); }
  bool takeSettingsMainFocusRequest() { return std::exchange(settingsMainFocus_,false); }
  bool takeSettingsRaiseRequest() { return std::exchange(settingsRaise_,false); }
  void cancelNativeSettings();
  void failNativeSettings();
  std::optional<double> nextIdleWorkDelay() const;
  void setWindowChrome(StudioWindowChrome* chrome) { windowChrome_ = chrome; }
  bool requestClose();
  bool requestOpenDocument(const std::filesystem::path& path);
  const std::filesystem::path& projectPath() const { return projectPath_; }
  void checkpointRecovery() { persistSession(); }
  bool shouldClose() const { return quitRequested_; }
  ImVec4 workspaceColor() const { return editorColor(appearance_.activePalette().workspace); }
  const StudioProject& project() const { return project_; }
  const ProjectFontAsset* activeProjectFont();
  const ProjectFontAsset* marketplaceSample() const { return showWidgetStore_ ? marketplace_.sample() : nullptr; }
  void setPreparedProjectFont(const std::string& id) { preparedProjectFont_ = id; }
  const std::string& selectedNodeId() const {
    static const std::string empty;
    return selectedIds_.empty() ? empty : selectedIds_.back();
  }
  const std::vector<std::string>& selectedNodeIds() const { return selectedIds_; }
  size_t undoCount() const { return past_.size(); }
  const PreviewReport& designReport() const { return designRenderer_.report(); }
  const std::vector<PreviewItem>& editTargets() const { return hierarchyItems_; }

 private:
  StudioWindowChrome* windowChrome_ = nullptr;
  StudioProject project_;
  std::vector<StudioProject> past_;
  std::vector<StudioProject> future_;
  SnapshotManager snapshots_;
  std::optional<StudioProject> previewProject_;
  bool previewScrollReset_ = true;
  NativePreview previewRenderer_;
  NativePreview designRenderer_;
  PlotSeriesEditor plotEditor_;
  NativeCanvas canvasController_;
  std::vector<PreviewItem> hierarchyItems_;
  ImVec2 canvasOrigin_{};
  ImVec2 canvasOffset_{};
  int canvasZoomPercent_ = 100;
  struct CanvasPan { ImVec2 pointer, offset; };
  std::optional<CanvasPan> canvasPan_;
  std::filesystem::path projectPath_;
  std::unique_ptr<Isfs::Reader> isfsRevision_;
  bool projectEditable_ = true;
  bool welcomeOpen_ = false;
  bool showCommunity_ = false, showNotifications_ = false;
  std::optional<StudioText> pendingSecondaryFocus_;
  void focusSecondary(StudioText title);
  StudioNews news_;
  size_t newsIndex_ = 0;
  std::chrono::steady_clock::time_point newsAdvanceAt_{};
  bool newsCarouselVisible_ = false;
  StudioUpdates::Status previousUpdateStatus_ = StudioUpdates::Status::Idle;
  std::optional<StudioText> updateFailureNotice_;
  bool updateFailureRead_ = false, updateFailureDismissed_ = false;
  std::vector<std::filesystem::path> thirdPartyLicenses_;
  std::optional<std::filesystem::path> noticeDirectory_;
  std::optional<Json> contributorRegistry_;
  std::filesystem::path selectedThirdPartyLicense_;
  std::string thirdPartyLicenseText_, studioLicenseText_;
  bool aboutResourcesLoaded_ = false;
  bool welcomeAllRecent_ = false;
  StudioLocale locale_;
  EditorAppearance appearance_;
  NativeImageCache* images_ = nullptr;
  StudioWidgetLibrary widgetLibrary_;
  std::shared_ptr<StudioExtensionCatalog> extensions_ = std::make_shared<StudioExtensionCatalog>();
  bool showWidgetLibrary_ = false;
  bool showWidgetStore_ = false;
  bool exportLibraryWidget_ = false;
  size_t widgetBaseIndex_ = 0;
  std::string librarySelection_, libraryName_, libraryImportPath_, libraryExportPath_, libraryStatus_;
  struct WidgetDraft {
    std::optional<LibraryWidget> original;
    std::string name, initialName, canvasId, wrapperId, error;
    enum class Action { None, Save, SaveCopy, Discard, KeepEditing };
    Action action = Action::None;
    bool blank = false;
    bool confirmDiscard = false;
  };
  std::optional<WidgetDraft> widgetDraft_;
  std::unique_ptr<StudioApp> widgetEditor_;
  bool closeAfterWidgetDraft_ = false;
  std::vector<std::filesystem::path> recentProjects_;
  std::string savedState_;
  std::string fileStatus_;
  std::string fileError_;
  std::string exportPath_;
  std::string imagePath_, imageEditNode_, imageError_;
  enum class PendingAction { None, New, Open, Exit };
  enum class FileDialog { None, Open, SaveAs, ExportCpp, ExportAndroid, ExportMacOS, ExportIOS,
                          ExportPython, ExportCSharp, ExportJava, ExportC, ExportRust };
  PendingAction pendingAction_ = PendingAction::None;
  std::filesystem::path pendingDocument_;
  struct NewProjectSetup {
    std::string name = "MyProject";
    std::string location;
    int device = 0, width = 1280, height = 720;
    bool addWindow = true, title = true, close = false;
    bool confirmExisting = false;
    std::optional<bool> replaceAdopt;
    std::optional<Isfs::DestinationRevision> replaceRevision;
    std::string error;
#ifdef STUDIO_ISEP_LOCAL
    nlohmann::json isepTemplate;
    std::shared_ptr<const StudioProject> templateDocument;
#endif
  };
  std::optional<NewProjectSetup> newProject_;
  bool openNewProject_ = false;
  FileDialog fileDialog_ = FileDialog::None;
  CppRenderer exportCppRenderer_ = CppRenderer::OpenGL;
  std::array<std::string, 3> cppPackPaths_;
  bool openFilePopup_ = false;
  bool openUnsavedPopup_ = false;
  bool quitRequested_ = false;
  bool interactiveEdit_ = false;
  bool canvasNeedsSync_ = true;
  std::map<std::string, std::array<float, 4>> canvasGeometry_;
  std::string pickerPath_;
  std::filesystem::path overwritePath_;
  std::optional<Isfs::DestinationRevision> overwriteRevision_;
  bool openProjectPicker_ = false;
  struct SettingsDraft {
    EditorAppearance baseline;
    size_t language;
    StudioUpdatePreferences updates;
    int section = 0;
    std::string error;
    std::array<std::optional<bool>,4> designerPanels{};
    bool startupChanged=false, previewsChanged=false;
  };
  std::optional<SettingsDraft> settingsDraft_;
  bool settingsWindowFailed_ = false, settingsMainFocus_ = false, settingsRaise_ = false;
  StudioApp* settingsHost_ = nullptr;
  bool applyNativeSettings();
  bool showUpdates_ = false, updatesFocus_ = false;
  void openUpdates();
  int aboutDetail_ = 0;
  StudioUpdates updates_;
  std::optional<StudioText> updatesError_;
  bool appearanceDirty_ = true;
  bool persistenceEnabled_ = true;
  bool recoveryDirty_ = false;
  bool historyDirty_ = false;
  int64_t lastPersistAttemptMs_ = 0;
  RecoverySession recoverySession_;
  std::optional<ProjectHistoryFile> historyFile_;
  std::vector<RecoveryCandidate> recoveryCandidates_;
  bool openRecoveryPopup_ = false;
  std::optional<size_t> discardRecoveryIndex_;
  std::string recoveryOriginPath_;

  std::vector<std::string> selectedIds_;
  std::string designTabRoot_;
  std::optional<std::array<int, 2>> canvasDimensions_;
  bool openCanvasDimensions_ = false;
  bool widgetShortcutFocus_ = false;
  bool focusWidgetInspector_ = false;
  bool previewMode_ = false;
  bool ideOpen_ = false;
  bool lastPreviewMode_ = false;
  bool snapToGrid_ = true;
  bool snapFreeToGrid_ = false, showCanvasGuides_ = true;
  bool snapEnabled() const { return project_.canvas.freePlacement ? snapFreeToGrid_ : snapToGrid_; }
  EditorLayout layout_;
  bool layoutDirty_ = false;
  bool useInitialDesignerLayout_ = false;
  bool showHistoryPanel_ = false;
  bool showBuildPanel_ = false;
  bool showAssistant_ = false;
  enum class DesignerRailTool { None, Widgets, Hierarchy, Code, Assistant };
  DesignerRailTool designerRailTool_ = DesignerRailTool::Widgets;
  StudioAssistantPanel assistant_;
  std::optional<ImVec4> assistantDock_;
  NativeBuild nativeBuild_;
  BuildProfileStore buildProfiles_;
  std::string buildProfileStatus_;
  std::string toolchainStatus_;
  bool showDiagnosticSource_ = false;
  std::vector<std::string> diagnosticSourceLines_;
  std::string diagnosticSourceTitle_;
  size_t diagnosticSourceLine_ = 0;
  bool scrollDiagnosticSource_ = false;
  CppEmitMode cppMode_ = CppEmitMode::Header;
  TargetLanguage codeLanguage_ = TargetLanguage::Cpp;
  std::optional<GeneratedCpp> codePreview_;
  std::optional<CppBundle> ideBundle_;
  CppRenderer ideCppRenderer_ = CppRenderer::OpenGL;
  std::string ideSelectedFile_;
  bool ideDocumentClosed_ = false;
  bool ideExplorerVisible_ = true;
  bool ideCompactExplorer_ = false;
  Code::Highlight generatedHighlight_, workspaceHighlight_;
  Code::Semantic semanticHighlight_;
  std::string workspaceSelection_, workspaceOriginal_, workspaceBuffer_, workspaceError_, newWorkspaceName_;
  std::optional<std::map<std::string, std::filesystem::path>> workspaceFileList_;
  bool showNewWorkspaceFile_ = false, workspaceText_ = false;
  bool launchCombinedPreview_ = false;
  bool refreshIdeBundle_ = false;
  std::optional<StudioProject> pendingWorkspaceMetadata_;
  int64_t lastEditMs_ = 0;
  bool pendingAutoSave_ = false;

  char snapshotLabelBuf_[128] = "";

  void commitChange(const StudioProject& next, bool recordUndo = true);
  void commitInteractiveChange(const StudioProject& next);
  bool hasUnsavedChanges() const;
  void requestAction(PendingAction action);
  void continuePendingAction();
  bool saveProject(bool saveAs = false);
  bool saveProjectTo(const std::filesystem::path& path, bool allowReplace);
  void requestProjectPicker(FileDialog mode);
  void renderProjectFilePicker();
  void renderUpdates();
  bool openProject(const std::filesystem::path& path, bool loadHistory = true);
  void rememberProject(const std::filesystem::path& path);
  void renderWelcome();
  void renderWelcomeToolbar(float width);
  void renderWelcomeProjects(float width);
  void renderWelcomeFeature(float width, bool compact);
  void renderWorkspaceTitle();
  void renderWorkspaceChrome();
  void renderDesignerDevices(bool toolbar);
  void renderDesignerAlignment(bool toolbar);
  void renderCanvasDimensions();
  void renderDesignTabs();
  void renderCodeActions(bool fileExplorer);
  const char* tr(StudioText key) const { return locale_.text(key); }
  std::string label(StudioText key, float maxWidth = 0.0f) const;
  void renderProjectDialogs();
  void renderNewProject();
  bool createProjectFromSetup(bool adopt, bool replace = false);
  void captureSnapshot(const std::string& label, SnapshotKind kind, bool skipSame = false);
  void bindHistory(const std::filesystem::path& path, bool loadExisting);
  void persistSession();
  void finishSession(bool discard = false);
  void resetRecoverySession();
  void renderRecoveryDialog();
  void undo();
  void redo();
  void selectNode(const std::string& id);
  bool isEditableWidget(const std::string& id) const;
  bool deleteWidgets(const std::vector<std::string>& ids);
  bool duplicateWidget(StudioProject next, const std::string& id);
  void renderWidgetContextMenu(const std::vector<PreviewItem>& items);
  void addWidgetToSelection(WidgetType type, const char* preset = nullptr);
  void insertWidgetIntoSelection(ImGuiNode node);
  void renderWidgetLibrary();
  void renderWidgetLibraryContent();
  void renderWidgetStore();
  StudioMarketplace marketplace_;
#ifdef STUDIO_ISEP_LOCAL
  struct LocalIsepView {
    LocalIsepView() = default;
    LocalIsepView(Isep::Selection current, std::vector<Isep::Widget> available,
                  std::optional<Isep::InstallationPlan> reviewed = {})
        : selection(std::move(current)), widgets(std::move(available)), plan(std::move(reviewed)) {}
    Isep::Selection selection;
    std::vector<Isep::Widget> widgets;
    std::optional<Isep::InstallationPlan> plan;
    std::shared_ptr<Isep::MarketplaceStage> catalog;
    Isep::CatalogRevocations restrictions;
    nlohmann::json afterPolicy;
    std::string diagnostic;
    nlohmann::json preset, iconMap, buildPin;
    std::string buildDestination, buildCategory;
    std::string iconPackage, iconContribution;
    std::shared_ptr<const StudioProject> templateDocument;
  };
  std::shared_ptr<std::atomic<bool>> catalogCancel_;
  FrameRequests::Job<LocalIsepView> isepJob_;
  LocalIsepView isep_;
  FrameRequests::Job<std::shared_ptr<Isep::NativeSession>> nativeJob_;
  std::vector<std::shared_ptr<Isep::NativeSession>> nativeSessions_;
  std::vector<std::shared_ptr<Isep::NativeSession>> revokedSessions_;
  uint64_t lastIsepSubmit_=0;
  FrameRequests::Job<nlohmann::json> catalogConfigJob_;
  nlohmann::json catalogConfig_;
  std::string catalogConfigPath_;
  uint64_t nativeProject_=0, nativeRequest_=0;
  bool nativeConsent_=false, reloadConsent_=false;
  uint64_t documentRevision_=0;
  Isep::ConsumerState reloadStart_;
  std::shared_ptr<Isep::Reload> reload_;
  FrameRequests::Job<std::shared_ptr<Isep::Reload>> preparation_;
  FrameRequests::Job<bool> publishing_;
  Isep::ConsumerState consumerState() const;
  void resetIsepProject();
  void pruneIsepInstances();
  std::string isepPath_, isepStatus_, isepRemove_;
  bool isepConsent_ = false, isepInitialized_ = false;
  void renderLocalIsep();
  bool showIsepAuthoring_ = false;
  struct IsepAuthoring {
    enum class Task { None, Identity, Validate, Assemble, Verify, Build };
    NativeProcess process;
    Task task = Task::None;
    std::chrono::steady_clock::time_point deadline;
    std::filesystem::path opened, artifact, verified;
    std::string root, compiler, recipe = "recipe.json", file = "recipe.json", buffer, original;
    std::string seed, output = "extension.isep", nativeRecipe, profiles;
    std::string id, name, author, publisher, publisherId, description, capabilities;
    std::string version = "1.0.0", license, licenseFile = "LICENSE.txt", logo = "logo.png";
    std::string compatibility = STUDIO_APP_VERSION;
    std::string log, status;
    int category = 0;
    bool reviewed = false, unsignedPackage = false, authorizeBuild = false, reviewReady = false, cancelled = false;
  } isepAuthor_;
  Code::Highlight isepAuthorHighlight_{FrameRequests::redraw};
  Code::Semantic isepAuthorSemantic_;
  void renderIsepAuthoring();
  void renderIsepSourceEditor();
  void pollIsepAuthoring();
  std::filesystem::path isepCompilerLocation() const;
  static StudioProject loadIsepTemplate(const Isep::ContributionLease &source);
  static Isep::ContributionLease acquireIsepTemplate(const nlohmann::json &reference);
  struct PendingIsepBuild {
    StudioProject project;
    BuildProfile profile;
    BuildSettings resolvedSettings;
    std::optional<CppBundle> bundle;
    std::vector<Isep::ContributionLease> sources;
    bool run = false, smoke = false;
  };
  FrameRequests::Job<PendingIsepBuild> isepBuildJob_;
  std::vector<Isep::ContributionLease> isepBuildSources_;
  std::shared_ptr<std::atomic<bool>> isepBuildCancel_, isepToolCancel_;
  std::chrono::steady_clock::time_point nextIsepBuildCheck_;
  std::string isepBuildError_;
  bool profileHasIsepInputs(const BuildProfile &profile) const;
  void requestIsepBuild(const BuildProfile &profile, bool run, bool smoke = false);
  enum class GeneratorOperation { Export, Build, Run };
  struct ExternalGeneratorResult {
    std::shared_ptr<Isep::GeneratorBuild> build;
    std::string status, profileId, fingerprint;
    nlohmann::json pin;
  };
  FrameRequests::Job<ExternalGeneratorResult> generatorJob_;
  std::shared_ptr<std::atomic<bool>> generatorCancel_;
  std::shared_ptr<Isep::GeneratorBuild> generatorBuild_;
  std::string generatorStatus_;
  uint64_t generatorBuiltRevision_ = 0, generatorBuiltDocument_ = 0;
  bool profileHasGenerator(const BuildProfile &) const;
  bool canRunGenerator(const BuildProfile &) const;
  void requestGenerator(const BuildProfile &,GeneratorOperation);
  void pollGenerator();
  void pollIsepBuild();
  ProjectSaveResult exportIsepDesktop(const BuildProfile &profile,const std::filesystem::path &path,
                                       const ProjectFontAsset *font);
  void pollLocalIsep();
  void renderIsepCatalog();
  nlohmann::json pendingIsepTemplate_;
  std::shared_ptr<const StudioProject> pendingIsepTemplateDocument_;
  bool isepAvailable(const nlohmann::json&, bool exporting = false) const;
  std::set<std::string> isepPins() const;
#endif
  std::string storeSearch_;
  std::map<std::string,std::string> marketFontChoices_;
  bool storeFocusSearch_ = false, storeCheckedCommunity_ = false;
  std::string widgetSearch_;
  std::set<std::string> widgetFavorites_;
  bool showWidgetFavorites_ = false;
  enum class StorePage { All, Widgets, Extensions, Fonts, Installed, Library, ImportedFonts, Updates, Sources };
  StorePage storePage_ = StorePage::All;
  bool storeNativeOnly_ = false;
  bool storeSortByName_ = false;
  bool storeImportWidget_ = false;
  struct ProjectFontPanel {
    bool open = false, focus = false, confirmed = false, distribute = false, restricted = false;
    struct Entry {
      std::string id, name;
      bool commercialRestricted = false;
      unsigned embeddingFlags = 0;
      bool official = false;
    };
    std::filesystem::path fontFile, noticeFile;
    std::string selection, status;
    std::vector<Entry> entries;
  } projectFontPanel_;
  std::string cachedProjectFontId_, preparedProjectFont_;
  std::optional<ProjectFontAsset> cachedProjectFont_;
  void openProjectFonts();
  void renderProjectFonts();
  void renderProjectFontContent();
  void openStoreFonts();
  std::string repositoryUrl_;
  std::optional<StudioText> repositoryNotice_;
  void renderMarketSources();
  void renderRepositoryManager();
  void renderMarketUpdates();
  void renderMarketTypeface(const char* family, bool installedOnly);
  bool showAboutStudio_ = false;
  void renderAboutStudio();
  void renderCommunity();
  void renderNotifications();
  void renderSecondaryWindows();
  bool hasUnreadNotifications() const;
  void observeUpdateNotifications();
  void renderExtensionCatalog();
  void renderStoreBanner();
  void openStoreLibrary(bool importWidget);
  void openWidgetDraft(std::string name, const ImGuiNode* base, const LibraryWidget* original = nullptr);
  void renderWidgetDraftToolbar();
  void handleWidgetDraftAction();
  void renderTopMenuBar();
  void renderWidgetPalette(float x, float y, float width, float height);
  bool beginWorkspacePanel(const char* id, EditorPanel panel, ImVec2 position, ImVec2 size);
  bool renderPanelHeading(StudioText title, EditorPanel panel, bool& visible);
  bool renderPanelSplitter(const char* id, ImVec2 pos, ImVec2 size, bool vertical, float current,
                          float maximum, float& preferred, bool reverse = false);
  void renderHierarchy(float x, float y, float width, float height);
  void renderCenterCanvas(float x, float y, float w, float h);
  void updateCanvasView(ImVec2 minimum, ImVec2 maximum);
  float canvasScale() const { return static_cast<float>(canvasZoomPercent_) / 100.0f; }
  void setCanvasZoom(int percent, ImVec2 anchor);
  void resetCanvasView();
  void renderRightInspector(float x, float y, float w, float h);
  bool renderImageProperties(ImGuiNode& node, const StudioProject& edited);
  void renderDesigner();
  void renderPreviewWorkspace();
  void renderPreviewCommands();
  void resetPreview();
  void renderCodeDrawer(float x, float y, float w, float h, bool fileExplorer = false);
  void renderIdeFiles(const CppBundle& bundle);
  void renderIdeExplorer(const CppBundle& bundle, bool compact);
  void renderIdeDocument(const CppBundle& bundle, bool compact);
  void renderNewWorkspaceFile();
  bool saveWorkspaceFile();
  void openWorkspaceFile(const std::string& name);
  bool workspaceDirty() const { return workspaceText_ && workspaceBuffer_ != workspaceOriginal_; }
  void resetWorkspaceEditor();
  void startCombinedPreview();
  std::optional<std::filesystem::path> customPreviewPath() const;
  void renderVersionHistoryWindow();
  void renderBuildWindow();
  void renderDiagnosticSource();
  void renderNodeTree(const std::vector<ImGuiNode>& nodes, const std::string& parent = {}, int depth = 0);
};

}  // namespace ImGuiStudio
