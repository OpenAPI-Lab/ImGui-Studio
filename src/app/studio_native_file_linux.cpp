#include "studio_native_file.hpp"
#include "imguistudio/build/studio_process.hpp"

#include <chrono>
#include <thread>

#ifdef STUDIO_FILE_PORTAL
#include <dbus/dbus.h>
#endif

namespace ImGuiStudio {
namespace {

#ifdef STUDIO_FILE_PORTAL
constexpr auto portal = "org.freedesktop.portal.Desktop";
constexpr auto desktop = "/org/freedesktop/portal/desktop";
constexpr auto chooser = "org.freedesktop.portal.FileChooser";
constexpr auto requestInterface = "org.freedesktop.portal.Request";

using Message = std::unique_ptr<DBusMessage, decltype(&dbus_message_unref)>;

std::filesystem::path decodeFileUri(std::string_view uri) {
  if (!uri.starts_with("file:///")) return {};
  uri.remove_prefix(7);
  const auto digit = [](char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
  };
  std::string path;
  for (size_t i = 0; i < uri.size(); ++i) {
    if (uri[i] != '%') { path.push_back(uri[i]); continue; }
    if (uri.size()-i < 3) return {};
    const int high = digit(uri[i+1]), low = digit(uri[i+2]);
    if (high < 0 || low < 0 || (high == 0 && low == 0)) return {};
    path.push_back(static_cast<char>(high*16+low));
    i += 2;
  }
  return pathFromUtf8(path);
}

struct PortalConnection {
  DBusConnection* connection = dbus_bus_get_private(DBUS_BUS_SESSION, nullptr);
  ~PortalConnection() {
    if (connection) { dbus_connection_close(connection); dbus_connection_unref(connection); }
  }
};

template<class Callback>
bool portalOption(DBusMessageIter& options, const char* key, const char* signature, Callback value) {
  DBusMessageIter entry, variant;
  return dbus_message_iter_open_container(&options, DBUS_TYPE_DICT_ENTRY, nullptr, &entry) &&
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key) &&
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, signature, &variant) &&
    value(variant) && dbus_message_iter_close_container(&entry, &variant) &&
    dbus_message_iter_close_container(&options, &entry);
}

FilePickResult portalSelection(const FilePickRequest& request) {
  const PortalConnection session;
  auto* bus = session.connection;
  if (!bus) return {{}, true};
  dbus_connection_set_exit_on_disconnect(bus, false);
  const bool saving = request.mode == FilePickMode::Save;
  const Message call(dbus_message_new_method_call(portal, desktop, chooser, saving ? "SaveFile" : "OpenFile"),
                     dbus_message_unref);
  if (!call) return {{}, true};

  const char* token = "studio_file";
  // Subscribe before sending so a quick cancel or selection cannot be lost.
  const std::string rule = std::string("type='signal',sender='")+portal+"',interface='"+requestInterface+
    "',member='Response',path_namespace='/org/freedesktop/portal/desktop/request'";
  DBusError error;
  dbus_error_init(&error);
  dbus_bus_add_match(bus, rule.c_str(), &error);
  const bool subscribed = !dbus_error_is_set(&error);
  dbus_error_free(&error);
  if (!subscribed) return {{}, true};

  DBusMessageIter args, options;
  dbus_message_iter_init_append(call.get(), &args);
  const char* parent = "";  // The portal permits a parentless chooser on all compositors.
  const char* title = request.title.c_str();
  const char* filename = request.filename.c_str();
  const auto folder = pathToUtf8(request.folder);
  const dbus_bool_t directory = request.mode == FilePickMode::Directory;
  if (!(dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &parent) &&
        dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &title) &&
        dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &options) &&
        portalOption(options, "handle_token", "s", [&](auto& v) {
          return dbus_message_iter_append_basic(&v, DBUS_TYPE_STRING, &token);
        }) &&
        (saving || portalOption(options, "directory", "b", [&](auto& v) {
          return dbus_message_iter_append_basic(&v, DBUS_TYPE_BOOLEAN, &directory);
        })) &&
        (folder.empty() || portalOption(options, "current_folder", "ay", [&](auto& v) {
          DBusMessageIter array;
          const auto* bytes = folder.c_str();
          return dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "y", &array) &&
            dbus_message_iter_append_fixed_array(&array, DBUS_TYPE_BYTE, &bytes, static_cast<int>(folder.size()+1)) &&
            dbus_message_iter_close_container(&v, &array);
        })) &&
        (!saving || request.filename.empty() || portalOption(options, "current_name", "s", [&](auto& v) {
          return dbus_message_iter_append_basic(&v, DBUS_TYPE_STRING, &filename);
        })))) return {{}, true};

  if (!directory && !request.extensions.empty() && !portalOption(options, "filters", "a(sa(us))", [&](auto& v) {
    DBusMessageIter filters;
    if (!dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "(sa(us))", &filters)) return false;
    const auto appendFilter = [&](const char* name, const std::vector<std::string>& patterns) {
      DBusMessageIter filter, rules;
      if (!dbus_message_iter_open_container(&filters, DBUS_TYPE_STRUCT, nullptr, &filter) ||
          !dbus_message_iter_append_basic(&filter, DBUS_TYPE_STRING, &name) ||
          !dbus_message_iter_open_container(&filter, DBUS_TYPE_ARRAY, "(us)", &rules)) return false;
      for (const auto& pattern : patterns) {
        DBusMessageIter item;
        const dbus_uint32_t glob = 0;
        const auto* value = pattern.c_str();
        if (!dbus_message_iter_open_container(&rules, DBUS_TYPE_STRUCT, nullptr, &item) ||
            !dbus_message_iter_append_basic(&item, DBUS_TYPE_UINT32, &glob) ||
            !dbus_message_iter_append_basic(&item, DBUS_TYPE_STRING, &value) ||
            !dbus_message_iter_close_container(&rules, &item)) return false;
      }
      return dbus_message_iter_close_container(&filter, &rules) &&
        dbus_message_iter_close_container(&filters, &filter);
    };
    std::vector<std::string> patterns;
    for (const auto& extension : request.extensions) patterns.push_back("*"+extension);
    return appendFilter(patterns.front().c_str(), patterns) && appendFilter("*", {"*"}) &&
      dbus_message_iter_close_container(&v, &filters);
  })) return {{}, true};

  if (!dbus_message_iter_close_container(&args, &options)) return {{}, true};
  const Message reply(dbus_connection_send_with_reply_and_block(bus, call.get(), 3500, nullptr),
                      dbus_message_unref);
  const char* handle = nullptr;
  if (!reply || !dbus_message_get_args(reply.get(), nullptr, DBUS_TYPE_OBJECT_PATH, &handle, DBUS_TYPE_INVALID))
    return {{}, true};
  do {
    while (auto* incoming = dbus_connection_pop_message(bus)) {
      const Message signal(incoming, dbus_message_unref);
      if (!dbus_message_is_signal(incoming, requestInterface, "Response") ||
          !dbus_message_has_path(incoming, handle)) continue;
      if (!dbus_message_has_signature(incoming, "ua{sv}")) return {{}, true};
      DBusMessageIter result, fields;
      dbus_message_iter_init(incoming, &result);
      dbus_uint32_t status = 2;
      dbus_message_iter_get_basic(&result, &status);
      if (status != 0) return {{}, status != 1};
      dbus_message_iter_next(&result);
      for (dbus_message_iter_recurse(&result, &fields); dbus_message_iter_get_arg_type(&fields);
           dbus_message_iter_next(&fields)) {
        DBusMessageIter field, wrapped, uris;
        const char* key = nullptr;
        dbus_message_iter_recurse(&fields, &field);
        dbus_message_iter_get_basic(&field, &key);
        if (std::string_view(key) != "uris") continue;
        dbus_message_iter_next(&field);
        dbus_message_iter_recurse(&field, &wrapped);
        if (dbus_message_iter_get_arg_type(&wrapped) != DBUS_TYPE_ARRAY) return {{}, true};
        dbus_message_iter_recurse(&wrapped, &uris);
        if (dbus_message_iter_get_arg_type(&uris) != DBUS_TYPE_STRING) return {{}, true};
        const char* uri = nullptr;
        dbus_message_iter_get_basic(&uris, &uri);
        auto path = decodeFileUri(uri);
        return {path, path.empty()};
      }
      return {{}, true};
    }
  } while (dbus_connection_read_write(bus, -1));
  return {{}, true};
}
#endif

FilePickResult desktopSelection(const FilePickRequest& request) {
  const bool saving = request.mode == FilePickMode::Save;
  const bool directory = request.mode == FilePickMode::Directory;
  const auto suggested = pathToUtf8(request.folder / pathFromUtf8(request.filename));
  const auto launch = [&](const char* program, std::vector<std::string> arguments) -> FilePickResult {
    NativeProcess process;
    if (!process.start({program, {}, std::move(arguments)})) return {{}, true};
    std::string output;
    while (process.running()) {
      process.poll();
      output += process.takeOutput();
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if (process.exitCode() == 1) return {};
    if (process.exitCode() != 0 || !output.ends_with('\n')) return {{}, true};
    output.pop_back();
    auto path = pathFromUtf8(output);
    return {path, !path.is_absolute()};
  };

  std::string patterns;
  for (const auto& extension : request.extensions) {
    if (!patterns.empty()) patterns += ' ';
    patterns += "*"+extension;
  }
  std::vector<std::string> kde{"--title", request.title,
    directory ? "--getexistingdirectory" : saving ? "--getsavefilename" : "--getopenfilename", suggested};
  if (!directory && !patterns.empty()) kde.push_back(patterns);
  auto picked = launch("kdialog", std::move(kde));
  if (!picked.unavailable) return picked;

  std::vector<std::string> gtk{"--file-selection", "--title="+request.title, "--filename="+suggested};
  if (directory) gtk.push_back("--directory");
  if (saving) gtk.push_back("--save");
  if (!directory && !patterns.empty()) gtk.push_back("--file-filter="+patterns);
  return launch("zenity", std::move(gtk));
}

} // namespace

FilePickResult pickNativeFile(const FilePickRequest& request) {
#ifdef STUDIO_FILE_PORTAL
  const auto picked = portalSelection(request);
  if (!picked.unavailable) return picked;
#endif
  return desktopSelection(request);
}

} // namespace ImGuiStudio
