#include "studio_ui.hpp"
#include "studio_secondary.hpp"
#include "studio_workspace_files.hpp"
#include "compiler.hpp"
#include <misc/cpp/imgui_stdlib.h>
#include <sstream>

namespace ImGuiStudio {
namespace {
namespace fs=std::filesystem;
using Json=Isep::Json;
constexpr std::array categories{"widget","extension","font","theme","icon","template","workspace",
  "backend","language","target","sdk","tool","toolchain"};

fs::path authorRoot(const std::string& text) {
  if (text.empty()) throw std::runtime_error("Choose an existing extension project directory.");
  const auto root=fs::canonical(pathFromUtf8(text));
  if (!fs::is_directory(root)) throw std::runtime_error("Expected a directory.");
  return root;
}

fs::path authorFile(const fs::path& root,const std::string& name,bool create=false) {
  const auto path=workspaceFile(root,name,create);
  if (!path) throw std::runtime_error("Expected a safe project-relative file path.");
  return *path;
}

void saveAuthorFile(const fs::path& path,const std::string& text,bool replace) {
  const auto result=writeTextFileAtomically(text,path,workspaceTextLimit,replace);
  if (!result) throw std::runtime_error(result.error);
}

Json dependencyList() { return {{"packages",Json::array()},{"external",Json::array()}}; }

Json readAuthorDiagnostics(const std::string& text) {
  return Json::parse(text,nullptr,false);
}
}

void StudioApp::pollIsepAuthoring() {
  auto& panel=isepAuthor_;
  using Task=IsepAuthoring::Task;
  if (panel.task==Task::None) return;
  auto& child=panel.process;
  if (std::chrono::steady_clock::now()>=panel.deadline && child.running()) {
    panel.cancelled=true;
    child.cancel();
  }
  child.poll();
  panel.log+=child.takeOutput();
  if (panel.log.size()>1024*1024) panel.log.erase(0,panel.log.size()-1024*1024);
  if (child.running()) return;
  const auto task=std::exchange(panel.task,Task::None);
  if (panel.cancelled) { panel.status="Operation cancelled or timed out."; return; }
  if (child.exitCode()!=0) { panel.status="Extension Compiler failed. See the report below."; return; }
  if (task==Task::Identity) {
    const auto response=readAuthorDiagnostics(panel.log);
    if (!response.is_object() || !response.contains("developerId") || !response.at("developerId").is_string()) {
      panel.status="Extension Compiler returned an invalid identity report.";
      return;
    }
    panel.publisherId=response.at("developerId").get<std::string>();
  }
  if (task==Task::Assemble) {
    // Extension Compiler verifies all members before committing the artifact.
    panel.verified=panel.artifact;
    panel.reviewReady=true;
  }
  panel.status="Extension Compiler completed successfully.";
}

void StudioApp::renderIsepAuthoring() {
  using Task=IsepAuthoring::Task;
  auto& panel=isepAuthor_;
  SecondaryWindow window(label(StudioText::IsepAuthoring).c_str(),showIsepAuthoring_,{910,730},appearance_);
  if (!window) return;
  secondaryHeading(tr(StudioText::IsepAuthoring),StudioGlyph::Code,appearance_);
  const auto input=[](const char* caption,std::string& value) { ImGui::InputText(caption,&value); };
  const auto run=[&](Task task,std::vector<std::string> args,const fs::path& root,bool sign) {
    auto compiler=panel.compiler.empty() ? isepCompilerLocation() : pathFromUtf8(panel.compiler);
    if (!compiler.is_absolute() || !fs::is_regular_file(compiler))
      throw std::runtime_error("Provide the absolute path to a trusted Extension Compiler executable.");
    if (sign) {
      if (panel.seed.empty()) throw std::runtime_error("Choose a private seed file or explicitly allow an unsigned recipe.");
      const auto seed=fs::canonical(pathFromUtf8(panel.seed));
      if (!fs::is_regular_file(seed))
        throw std::runtime_error("Choose an existing private signing seed.");
      const auto relative=seed.lexically_relative(root);
      if (!relative.empty() && *relative.begin()!="..")
        throw std::runtime_error("Keep the private signing seed outside the project directory.");
      args.push_back("--sign-file");
      args.push_back(pathToUtf8(seed));
    }
    panel.log.clear();
    if (!panel.process.start({compiler,root,std::move(args)})) throw std::runtime_error(panel.process.error());
    panel.task=task;
    panel.cancelled=false;
    panel.deadline=std::chrono::steady_clock::now()+std::chrono::minutes(30);
    panel.status="Extension Compiler is running.";
  };
  const auto guarded=[&](auto action) {
    try { action(); }
    catch (const std::exception& error) { panel.status=error.what(); }
  };
  const auto load=[&](const fs::path& path) {
    if (panel.buffer!=panel.original) throw std::runtime_error("Save or discard the current file before opening another.");
    const auto text=readTextFile(path,workspaceTextLimit);
    if (!text || text.text.find('\0')!=std::string::npos) throw std::runtime_error("Expected a readable text file.");
    panel.opened=path;
    panel.original=panel.buffer=text.text;
  };

  ImGui::BeginDisabled(panel.task!=Task::None);
  input(tr(StudioText::IsepAuthorProject),panel.root);
  input(tr(StudioText::IsepAuthorCompiler),panel.compiler);
  input(tr(StudioText::IsepAuthorSeed),panel.seed);
  input(tr(StudioText::IsepAuthorRecipe),panel.recipe);
  if (ImGui::CollapsingHeader(tr(StudioText::IsepAuthorNew))) {
    ImGui::Combo(tr(StudioText::IsepAuthorCategory),&panel.category,categories.data(),int(categories.size()));
    input("Package ID",panel.id);
    input("Name",panel.name);
    input("Version",panel.version);
    input("Description",panel.description);
    input("Original author",panel.author);
    input("Publisher name",panel.publisher);
    input("Publisher ID",panel.publisherId);
    if (ImGui::Button(tr(StudioText::IsepAuthorIdentity))) guarded([&] {
      run(Task::Identity,{"identity-key"},authorRoot(panel.root),true);
    });
    input("License expression",panel.license);
    input("Full license file",panel.licenseFile);
    input("Logo file",panel.logo);
    input("Studio compatibility",panel.compatibility);
    input("Capabilities (space separated)",panel.capabilities);
    ImGui::Checkbox(tr(StudioText::IsepAuthorReviewed),&panel.reviewed);
    if (ImGui::Button(tr(StudioText::IsepAuthorCreate))) guarded([&] {
      if (panel.buffer!=panel.original) throw std::runtime_error("Save or discard your edits first.");
      const auto root=authorRoot(panel.root);
      const auto recipe=authorFile(root,panel.recipe,true);
      if (recipe.parent_path()!=root) throw std::runtime_error("Create the recipe at the root of the extension project.");
      if (fs::exists(recipe)) throw std::runtime_error("The recipe already exists. Open it for editing.");
      const auto logo=authorFile(root,panel.logo);
      const auto license=authorFile(root,panel.licenseFile);
      const auto descriptorName=pathToUtf8(recipe.stem())+".descriptor.json";
      const auto descriptor=authorFile(root,descriptorName,true);
      if (fs::exists(descriptor)) throw std::runtime_error("The starter descriptor filename already exists.");
      if (panel.id.empty() || panel.name.empty() || panel.author.empty() || panel.description.empty() ||
          panel.publisher.empty() || !panel.publisherId.starts_with("dev-") || panel.license.empty())
        throw std::runtime_error("Complete the identity, project metadata and license fields first.");
      const std::string type=categories.at(static_cast<size_t>(panel.category));
      auto capabilities=Json::array();
      std::istringstream tokens(panel.capabilities);
      for (std::string token;tokens>>token;) capabilities.push_back(token);
      if (type=="widget" && capabilities.empty()) capabilities.push_back("widget.design");
      const auto empty=Json::array();
      const auto any=Json::array({"any"});
      const auto compatible=panel.compatibility.starts_with('{') ? Json::parse(panel.compatibility) : Json(panel.compatibility);
      Json body={{"label",panel.name}};
      if (type=="widget") {
        body.update({{"propertySchemaVersion",1},{"renderer",{{"kind","builtin"},{"id","imgui.slider_float"}}},
          {"properties",Json::array({{{"id","value"},{"label","Value"},{"type","number"},{"default",0.5},
                                     {"minimum",0},{"maximum",1}}})},
          {"export",Json::array({{{"target","cpp"},{"recipe","imgui.slider_float"},{"variantIds",empty}}})}});
      } else {
        body.update({{"adapterId","select-the-consumer-adapter"},{"resources",Json::object()},{"options",Json::object()}});
      }
      const Json component={{"id","main"},{"version",panel.version},{"type",type},{"name",panel.name},
        {"capabilities",capabilities},{"descriptor",descriptorName},{"descriptorVersion",1},
        {"requirements",{{"studio",compatible},{"features",empty},{"platforms",any},{"architectures",any}}},
        {"dependencies",dependencyList()},{"permissions",empty},{"fileSetIds",Json::array({"descriptor"})},
        {"variantIds",empty},{"optional",false},
        {"activation",{{"mode",type=="widget" ? "host-recipe" : "data"},{"reload","immediate"}}}};
      const auto logical=[&](const fs::path& path) { return pathToUtf8(path.lexically_relative(root),true); };
      const auto logoName=logical(logo), licenseName=logical(license);
      if (logoName==licenseName || logoName==descriptorName || licenseName==descriptorName)
        throw std::runtime_error("Use different files for the logo, license and descriptor.");
      const Json manifest={{"format",{{"name","isep"},{"major",1},{"minor",0},{"requiredFeatures",empty}}},
        {"id",panel.id},{"version",panel.version},{"name",panel.name},{"description",panel.description},
        {"authors",Json::array({{{"name",panel.author}}})},{"publisher",{{"id",panel.publisherId},{"name",panel.publisher}}},
        {"license",{{"expression",panel.license},{"texts",Json::array({licenseName})},{"notices",empty}}},
        {"logo",logoName},{"thirdParty",empty},{"type",type},{"capabilities",capabilities},
        {"contributions",Json::array({component})},{"compatibility",{{"studio",compatible},{"requiredFeatures",empty}}},
        {"platforms",any},{"architectures",any},{"dependencies",dependencyList()},{"permissions",empty},
        {"variants",empty},{"integrity",{{"algorithm","sha256"},{"indexSha256",std::string(64,'0')}}},
        {"fileSets",Json::array({{{"id","common"},{"role","common"},{"ranges",empty}},
                                 {{"id","descriptor"},{"role","descriptor"},{"ranges",empty}}})}};
      const Json data={{"redistributionReviewed",panel.reviewed},{"manifest",manifest},
        {"files",Json::array({{{"path",logoName},{"source",logoName},{"group","common"}},
          {{"path",licenseName},{"source",licenseName},{"group","common"}},
          {{"path",descriptorName},{"source",descriptorName},{"group","descriptor"}}})}};
      saveAuthorFile(descriptor,Isep::canonicalAuthoring(body.dump()),false);
      saveAuthorFile(recipe,data.dump(2)+"\n",false);
      panel.file=panel.recipe;
      load(recipe);
      panel.status=type=="widget" ? "Starter created. Review and edit the recipe and descriptor."
                                  : "Starter created. Set the consumer adapter and resource options before packaging.";
    });
  }

  input(tr(StudioText::IsepAuthorEditFile),panel.file);
  if (ImGui::Button(tr(StudioText::IsepAuthorOpen))) guarded([&] {
    load(authorFile(authorRoot(panel.root),panel.file));
  });
  if (!panel.opened.empty()) {
    ImGui::TextUnformatted(pathToUtf8(panel.opened).c_str());
    renderIsepSourceEditor();
    ImGui::BeginDisabled(panel.buffer==panel.original);
    if (ImGui::Button(tr(StudioText::WorkspaceSaveFile))) guarded([&] {
      const auto root=authorRoot(panel.root);
      if (authorFile(root,pathToUtf8(panel.opened.lexically_relative(root),true))!=panel.opened)
        throw std::runtime_error("The project path has changed.");
      const auto current=readTextFile(panel.opened,workspaceTextLimit);
      if (!current || current.text!=panel.original) throw std::runtime_error("The file changed on disk. Reopen before saving.");
      auto contents=panel.buffer;
      bool descriptor=pathToUtf8(panel.opened.filename()).ends_with(".descriptor.json");
      if (!descriptor) {
        const auto recipe=workspaceFile(root,panel.recipe);
        const auto text=recipe ? readTextFile(*recipe,workspaceTextLimit) : TextFileResult{};
        if (recipe && text) {
          const auto data=Json::parse(text.text,nullptr,false);
          if (data.is_object() && data.contains("manifest") && data["manifest"].is_object() &&
              data["manifest"].contains("contributions") && data["manifest"]["contributions"].is_array() &&
              data.contains("files") && data["files"].is_array()) {
            const auto relative=pathToUtf8(panel.opened.lexically_relative(recipe->parent_path()),true);
            for (const auto& assignment : data["files"]) {
              if (!assignment.is_object() || !assignment.contains("source") || assignment["source"]!=relative) continue;
              for (const auto& contribution : data["manifest"]["contributions"])
                if (contribution.is_object() && contribution.contains("descriptor") &&
                    assignment.contains("path") && contribution["descriptor"]==assignment["path"])
                  descriptor=true;
            }
          }
        }
      }
      if (descriptor)
        contents=Isep::canonicalAuthoring(contents);
      saveAuthorFile(panel.opened,contents,true);
      panel.original=panel.buffer=std::move(contents);
    });
    ImGui::SameLine();
    if (ImGui::Button(tr(StudioText::DiscardChanges))) panel.buffer=panel.original;
    ImGui::EndDisabled();
  }

  ImGui::Checkbox(tr(StudioText::IsepAuthorUnsigned),&panel.unsignedPackage);
  input(tr(StudioText::IsepAuthorArtifact),panel.output);
  const auto saved=[&] {
    if (panel.buffer!=panel.original) throw std::runtime_error("Save your changes before running Extension Compiler.");
    return authorRoot(panel.root);
  };
  if (ImGui::Button(tr(StudioText::IsepAuthorValidate))) guarded([&] {
    const auto root=saved();
    run(Task::Validate,{"validate",pathToUtf8(authorFile(root,panel.recipe))},root,!panel.unsignedPackage);
  });
  ImGui::SameLine();
  if (ImGui::Button(tr(StudioText::IsepAuthorPack))) guarded([&] {
    const auto root=saved();
    const auto artifact=authorFile(root,panel.output,true);
    if (artifact.extension()!=".isep" || fs::exists(artifact))
      throw std::runtime_error("Use a new output filename ending in .isep.");
    panel.reviewReady=false;
    run(Task::Assemble,{"assemble",pathToUtf8(authorFile(root,panel.recipe)),pathToUtf8(artifact)},root,!panel.unsignedPackage);
    panel.artifact=artifact;
  });
  ImGui::SameLine();
  if (ImGui::Button(tr(StudioText::IsepAuthorVerify))) guarded([&] {
    const auto root=authorRoot(panel.root);
    run(Task::Verify,{"verify-all",pathToUtf8(authorFile(root,panel.output))},root,false);
  });
  if (panel.reviewReady && ImGui::Button(tr(StudioText::IsepAuthorReview))) {
    isepPath_=pathToUtf8(panel.verified);
    showWidgetStore_=true;
    showIsepAuthoring_=false;
  }
  if (ImGui::CollapsingHeader(tr(StudioText::IsepAuthorBuild))) {
    input("Native build recipe",panel.nativeRecipe);
    input("Build profiles file",panel.profiles);
    ImGui::Checkbox(tr(StudioText::IsepAuthorBuildConsent),&panel.authorizeBuild);
    ImGui::BeginDisabled(!panel.authorizeBuild);
    if (ImGui::Button(tr(StudioText::IsepAuthorBuild))) guarded([&] {
      panel.authorizeBuild=false;
      const auto root=saved();
      run(Task::Build,{"build",pathToUtf8(authorFile(root,panel.nativeRecipe)),
        pathToUtf8(authorFile(root,panel.profiles)),"--authorize-build"},root,false);
    });
    ImGui::EndDisabled();
  }
  ImGui::EndDisabled();
  if (panel.task!=Task::None && ImGui::Button(tr(StudioText::Cancel))) {
    panel.cancelled=true;
    panel.process.cancel();
  }
  if (!panel.status.empty()) ImGui::TextWrapped("%s",panel.status.c_str());
  if (!panel.log.empty() && ImGui::BeginChild("##IsepCompilerReport",{0,120})) {
    ImGui::TextUnformatted(panel.log.c_str());
  }
  if (!panel.log.empty()) ImGui::EndChild();
}
} // namespace ImGuiStudio
