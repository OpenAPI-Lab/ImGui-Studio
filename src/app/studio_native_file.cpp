#include "studio_native_file.hpp"
#include "imguistudio/project/studio_utf8_path.hpp"

#include <windows.h>
#include <shobjidl.h>
#include <memory>

namespace ImGuiStudio {
namespace {

struct ReleaseCom {
  template<class Interface> void operator()(Interface* value) const { value->Release(); }
};
struct Apartment {
  HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
};

} // namespace

FilePickResult pickNativeFile(const FilePickRequest& request) {
  const auto owner = GetActiveWindow();
  if (!owner) return {{}, true};
  const Apartment apartment;
  if (FAILED(apartment.result)) return {{}, true};

  const bool saving = request.mode == FilePickMode::Save;
  const bool directory = request.mode == FilePickMode::Directory;
  IFileDialog* raw = nullptr;
  const HRESULT created = CoCreateInstance(saving ? CLSID_FileSaveDialog : CLSID_FileOpenDialog,
    nullptr, CLSCTX_INPROC_SERVER, IID_IFileDialog, reinterpret_cast<void**>(&raw));
  if (FAILED(created)) return {{}, true};
  std::unique_ptr<IFileDialog, ReleaseCom> dialog(raw);
  FILEOPENDIALOGOPTIONS options{};
  if (FAILED(dialog->GetOptions(&options))) return {{}, true};
  options &= ~FOS_OVERWRITEPROMPT; // Studio confirms the exact destination before writing.
  options |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | FOS_PATHMUSTEXIST;
  if (directory) options |= FOS_PICKFOLDERS;
  else if (!saving) options |= FOS_FILEMUSTEXIST;
  if (FAILED(dialog->SetOptions(options))) return {{}, true};
  dialog->SetTitle(pathFromUtf8(request.title).c_str());

  if (!directory && !request.extensions.empty()) {
    std::wstring patterns;
    for (const auto& extension : request.extensions) {
      if (!patterns.empty()) patterns += L";";
      patterns += L"*" + pathFromUtf8(extension).wstring();
    }
    const COMDLG_FILTERSPEC filters[] = {{patterns.c_str(), patterns.c_str()}, {L"*.*", L"*.*"}};
    dialog->SetFileTypes(2, filters);
    if (saving) dialog->SetDefaultExtension(pathFromUtf8(request.extensions.front().substr(1)).c_str());
  }
  if (!request.folder.empty()) {
    IShellItem* item = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(request.folder.c_str(), nullptr, IID_IShellItem,
                                            reinterpret_cast<void**>(&item)))) {
      std::unique_ptr<IShellItem, ReleaseCom> initialFolder(item);
      dialog->SetFolder(initialFolder.get());
    }
  }
  if (saving && !request.filename.empty()) dialog->SetFileName(pathFromUtf8(request.filename).c_str());

  const HRESULT selected = dialog->Show(owner);
  if (selected == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return {};
  if (FAILED(selected)) return {{}, true};
  IShellItem* item = nullptr;
  if (FAILED(dialog->GetResult(&item))) return {{}, true};
  std::unique_ptr<IShellItem, ReleaseCom> result(item);
  PWSTR value = nullptr;
  if (FAILED(result->GetDisplayName(SIGDN_FILESYSPATH, &value))) return {{}, true};
  std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> path(value, CoTaskMemFree);
  return {std::filesystem::path(path.get())};
}

} // namespace ImGuiStudio
