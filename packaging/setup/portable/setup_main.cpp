#include "../style.hpp"
#include "../ready_badge.hpp"
#include "setup_files.hpp"

#include <SDL.h>
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace setup::portable {
namespace {
#define STUDIO_GLYPH(name, asset, codepoint) constexpr unsigned icon##name = codepoint;
#include "../../../src/editor/studio_glyphs.inc"
#undef STUDIO_GLYPH

const char* pageFiles[]{"01-welcome", "02-license", "03-components", "04-location", "05-progress", "06-finish"};

ImU32 color(unsigned rgb, unsigned alpha = 255) {
    return IM_COL32(rgb >> 16, rgb >> 8 & 255, rgb & 255, alpha);
}

ImVec4 shade(unsigned rgb) {
    return ImGui::ColorConvertU32ToFloat4(color(rgb));
}

std::string sizeText(std::uintmax_t bytes) {
    char buffer[48];
    if (bytes < 1024 * 1024)
        std::snprintf(buffer, sizeof(buffer), "%.0f KiB", static_cast<double>(bytes) / 1024.0);
    else if (bytes < 1024ull * 1024 * 1024)
        std::snprintf(buffer, sizeof(buffer), "%.1f MiB", static_cast<double>(bytes) / (1024.0 * 1024));
    else
        std::snprintf(buffer, sizeof(buffer), "%.1f GiB", static_cast<double>(bytes) / (1024.0 * 1024 * 1024));
    return buffer;
}

std::string readText(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return "The text could not be opened.";
    std::string text;
    std::array<char, 4096> buffer{};
    while (text.size() < 192 * 1024 && (file.read(buffer.data(), buffer.size()) || file.gcount()))
        text.append(buffer.data(), static_cast<std::size_t>(file.gcount()));
    return text;
}

std::string paragraphText(std::string_view input) {
    std::string result;
    bool paragraph = false;
    while (!input.empty()) {
        const auto end = input.find('\n');
        auto line = input.substr(0, end);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        input = end == std::string_view::npos ? std::string_view{} : input.substr(end + 1);
        if (line.empty()) {
            paragraph = true;
            continue;
        }
        if (!result.empty()) result += paragraph ? "\n\n" : " ";
        result += line;
        paragraph = false;
    }
    return result;
}

struct Texture {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> handle{nullptr, SDL_DestroyTexture};
    float width{}, height{};
    static Surface read(const fs::path& path) {
        int width{}, height{}, components{};
        SDL_Surface* copy{};
        if (auto image = stbi_load(path.c_str(), &width, &height, &components, 4)) {
            if (auto view = SDL_CreateRGBSurfaceWithFormatFrom(image, width, height, 32, width * 4, SDL_PIXELFORMAT_RGBA32)) {
                copy = SDL_ConvertSurfaceFormat(view, SDL_PIXELFORMAT_RGBA32, 0);
                SDL_FreeSurface(view);
            }
            stbi_image_free(image);
        }
        return {copy, SDL_FreeSurface};
    }
    Texture(SDL_Renderer* renderer, const fs::path& path) {
        const auto image = read(path);
        if (!image) throw std::runtime_error("Could not load the installer image.");
        handle.reset(SDL_CreateTextureFromSurface(renderer, image.get()));
        if (!handle) throw std::runtime_error(SDL_GetError());
        SDL_SetTextureScaleMode(handle.get(), SDL_ScaleModeLinear);
        width = static_cast<float>(image->w);
        height = static_cast<float>(image->h);
    }
};

class Wizard {
public:
    Wizard(SDL_Window* window, SDL_Renderer* renderer, fs::path assets, Payload payload)
        : window_(window), renderer_(renderer), payload_(std::move(payload)), assets_(std::move(assets)),
          logo_(renderer, assets_ / "ImGui_Studio_Logo_Transparent.png"), mark_(renderer, assets_ / "app-icon.png"),
          license_(paragraphText(readText(assets_ / "LICENSE.txt"))) {
        auto& io = ImGui::GetIO();
        const auto load = [&](const char* file, float size) {
            auto* font = io.Fonts->AddFontFromFileTTF((assets_ / file).c_str(), size);
            if (!font) throw std::runtime_error("Could not load the installer font.");
            return font;
        };
        body_ = load("studio-regular.ttf", 15);
        bold_ = load("studio-semibold.ttf", 15);
        icons_ = load("tabler-outline.ttf", 22);
        io.FontDefault = body_;
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        setDestination(defaultDestination());
        const auto icon = Texture::read(assets_ / "app-icon.png");
        if (icon) SDL_SetWindowIcon(window_, icon.get());
    }

    bool running{true};
    Page page{Page::Welcome};
    bool accepted{}, samples{true}, launchEditor{true};
    const std::string& failure() const { return message_; }

    void setDestination(const fs::path& path) {
        const auto text = path.string();
        if (text.size() >= destination_.size()) throw std::runtime_error("The destination path is too long.");
        std::snprintf(destination_.data(), destination_.size(), "%s", text.c_str());
    }

    void close() {
        if (page == Page::Progress && worker_.joinable()) worker_.request_stop();
        else running = false;
    }

    void next() {
        switch (page) {
        case Page::Welcome: page = Page::License; break;
        case Page::License: if (accepted) page = Page::Components; break;
        case Page::Components: page = Page::Location; break;
        case Page::Location: start(); break;
        case Page::Finish:
            try {
                if (launchEditor) launch(payload_, completedPath_);
                running = false;
            } catch (const std::exception& error) { message_ = error.what(); }
            break;
        case Page::Progress: break;
        }
    }

    void poll() {
        if (page != Page::Progress) return;
        bool done;
        std::string error;
        {
            std::lock_guard lock(stateMutex_);
            done = done_;
            if (done) error = error_;
        }
        if (!done) return;
        if (worker_.joinable()) worker_.join();
        if (error.empty()) page = Page::Finish;
        else {
            page = Page::Location;
            message_ = std::move(error);
        }
    }

    void render() {
        const auto screen = ImGui::GetIO().DisplaySize;
        origin_ = {std::max(0.0f, (screen.x - width) / 2), std::max(0.0f, (screen.y - height) / 2)};
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(screen);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::Begin("##setup", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
        draw_ = ImGui::GetWindowDrawList();
        panel(0, 0, width, height, colors::surface, 12, colors::outline);
        panel(1, 1, width - 2, captionHeight, 0x181e36, 11);
        image(mark_, 12, 7, 24, 24);
        text(45, 10, "ImGui Studio Setup", 15, colors::text, true);
        if (captionButton(362, "Minimize", iconMinimize)) SDL_MinimizeWindow(window_);
        const bool maximum = (SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) != 0;
        if (captionButton(406, maximum ? "Restore" : "Maximize", maximum ? iconRestore : iconMaximize)) {
            if (maximum) SDL_RestoreWindow(window_);
            else SDL_MaximizeWindow(window_);
        }
        if (captionButton(450, "Close", iconClose)) close();
        switch (page) {
        case Page::Welcome: welcome(); break;
        case Page::License: license(); break;
        case Page::Components: components(); break;
        case Page::Location: location(); break;
        case Page::Progress: progress(); break;
        case Page::Finish: finish(); break;
        }
        actions();
        ImGui::End();
        ImGui::PopStyleVar();
    }

    bool isDraggable(SDL_Point point) const {
        return point.y >= origin_.y && point.y < origin_.y + captionHeight &&
               point.x >= origin_.x && point.x < origin_.x + 361;
    }

private:
    ImVec2 at(float x, float y) const { return {origin_.x + x, origin_.y + y}; }
    void cursor(float x, float y) const { ImGui::SetCursorScreenPos(at(x, y)); }

    void panel(float x, float y, float w, float h, unsigned rgb, float radius, unsigned outline = 0) {
        draw_->AddRectFilled(at(x, y), at(x + w, y + h), color(rgb), radius);
        if (outline) draw_->AddRect(at(x, y), at(x + w, y + h), color(outline), radius);
    }

    void text(float x, float y, std::string_view value, float size = 14, unsigned ink = colors::text,
              bool emphasis = false, float wrap = 0) {
        if (!value.empty()) draw_->AddText(emphasis ? bold_ : body_, size, at(x, y), color(ink),
                                          value.data(), value.data() + value.size(), wrap);
    }

    void icon(float x, float y, unsigned glyph, float size, unsigned ink = colors::violet) {
        const char encoded[]{static_cast<char>(0xe0 | glyph >> 12),
                             static_cast<char>(0x80 | (glyph >> 6 & 63)),
                             static_cast<char>(0x80 | (glyph & 63)), '\0'};
        draw_->AddText(icons_, size, at(x, y), color(ink), encoded);
    }

    void drawCheck(ImVec2 center, float size, ImU32 ink, float weight = checkMark::stroke) {
        const auto scale = size / checkMark::viewport;
        ImVec2 points[std::size(checkMark::points)];
        for (std::size_t i = 0; i < std::size(points); ++i) {
            const auto point = checkMark::points[i];
            points[i] = {center.x + point.x * scale, center.y + point.y * scale};
        }
        const auto stroke = weight * scale;
        draw_->AddPolyline(points, static_cast<int>(std::size(points)), ink, stroke);
        for (const auto point : points) draw_->AddCircleFilled(point, stroke / 2, ink);
    }

    void drawReadyBadge() {
        const auto scale = ImGui::GetIO().DisplayFramebufferScale;
        if (scale.x <= 0 || scale.y <= 0) return;
        const auto start = at(1 + readyBadge::left, captionHeight + readyBadge::top);
        const auto left = std::lround(start.x * scale.x);
        const auto top = std::lround(start.y * scale.y);
        const auto right = std::lround((start.x + readyBadge::size) * scale.x);
        const auto bottom = std::lround((start.y + readyBadge::size) * scale.y);
        const int pixelWidth = static_cast<int>(right - left);
        const int pixelHeight = static_cast<int>(bottom - top);
        if (pixelWidth <= 0 || pixelHeight <= 0) return;
        if (pixelWidth != badgeWidth_ || pixelHeight != badgeHeight_) {
            const auto pixels = readyBadge::rasterize(pixelWidth, pixelHeight);
            readyBadge_.reset(SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888,
                                               SDL_TEXTUREACCESS_STATIC, pixelWidth, pixelHeight));
            if (!readyBadge_ ||
                SDL_UpdateTexture(readyBadge_.get(), nullptr, pixels.data(), pixelWidth * sizeof(pixels[0])) != 0 ||
                SDL_SetTextureBlendMode(readyBadge_.get(), SDL_BLENDMODE_NONE) != 0 ||
                SDL_SetTextureScaleMode(readyBadge_.get(), SDL_ScaleModeNearest) != 0)
                throw std::runtime_error(SDL_GetError());
            badgeWidth_ = pixelWidth;
            badgeHeight_ = pixelHeight;
        }
        draw_->AddImage(reinterpret_cast<ImTextureID>(readyBadge_.get()),
                        {left / scale.x, top / scale.y}, {right / scale.x, bottom / scale.y});
    }

    void image(const Texture& image, float x, float y, float w, float h) {
        const auto factor = std::min(w / image.width, h / image.height);
        const auto iw = image.width * factor;
        const auto ih = image.height * factor;
        x += (w - iw) / 2;
        y += (h - ih) / 2;
        draw_->AddImage(reinterpret_cast<ImTextureID>(image.handle.get()), at(x, y), at(x + iw, y + ih));
    }

    void aurora(float x, float y, float w, float h, bool wide) {
        draw_->PushClipRect(at(x, y), at(x + w, y + h), true);
        draw_->AddRectFilledMultiColor(at(x, y), at(x + w, y + h),
            color(0x10132a), color(colors::surface), color(0x111222), color(0x14132c));
        const float base = y + h * (wide ? 0.61f : 0.78f);
        const auto a = at(x - 16, base - 14);
        const auto b = at(x + w * 0.49f, base + h * 0.52f);
        const auto c = at(x + w * 0.68f, base - h * 0.32f);
        const auto d = at(x + w + 16, base - h * 0.12f);
        const auto e = at(x - 23, base + h * 0.30f);
        const auto f = at(x + w * 0.51f, base - h * 0.36f);
        const auto g = at(x + w * 0.72f, base + h * 0.22f);
        const auto i = at(x + w + 22, base - h * 0.22f);
        for (const auto stroke : {28.f, 17.f, 9.f, 3.f, 1.f}) {
            const unsigned gain = stroke > 10 ? 18 : stroke > 3 ? 33 : 90;
            draw_->AddBezierCubic(a, b, c, d, color(0x813bfa, gain), stroke);
            draw_->AddBezierCubic(e, f, g, i, color(0x6353ff, gain), stroke);
        }
        if (wide) image(logo_, x + w / 2 - 83, y + 4, 166, h - 14);
        else image(logo_, x + 18, y + 61, w - 36, 184);
        draw_->PopClipRect();
    }

    bool captionButton(float x, const char* name, unsigned glyph) {
        cursor(x, 2);
        ImGui::PushID(name);
        const bool clicked = ImGui::InvisibleButton("##title", {42, 34});
        if (ImGui::IsItemHovered() || ImGui::IsItemFocused()) panel(x + 2, 4, 38, 30, 0x313857, 6);
        icon(x + 12, 10, glyph, 17, colors::text);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", name);
        ImGui::PopID();
        return clicked;
    }

    bool button(float x, float y, float w, const char* title, bool primary, bool enabled = true, float h = 40) {
        cursor(x, y);
        ImGui::PushStyleColor(ImGuiCol_Button, shade(primary ? colors::primary : colors::button));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, shade(primary ? 0x8959ff : 0x29375e));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, shade(primary ? 0x5f31ce : 0x182340));
        ImGui::BeginDisabled(!enabled);
        const auto clicked = ImGui::Button(title, {w, h});
        ImGui::EndDisabled();
        ImGui::PopStyleColor(3);
        return clicked;
    }

    void check(float x, float y, const char* title, bool& value) {
        cursor(x, y);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, shade(value ? colors::primary : colors::field));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, shade(value ? 0x8959ff : 0x252e4a));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, shade(value ? 0x5f31ce : 0x25355a));
        ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0, 0, 0, 0));
        ImGui::Checkbox(title, &value);
        ImGui::PopStyleColor(4);
        if (value && ImGui::IsItemVisible()) {
            const auto start = ImGui::GetItemRectMin();
            const auto side = ImGui::GetFrameHeight();
            drawCheck({start.x + side / 2, start.y + side / 2}, side * .82f,
                      ImGui::GetColorU32(ImGuiCol_CheckMark), checkMark::checkboxStroke);
        }
    }

    void heading(unsigned glyph, const char* title, const char* description) {
        icon(32, 51, glyph, 45);
        text(97, 53, title, 23, colors::text, true);
        text(98, 83, description, 14, colors::text, false, 373);
    }

    void welcome() {
        aurora(1, captionHeight, 228, pageHeight, false);
        text(246, 67, "Welcome to\nImGui Studio", 28, colors::text, true);
        text(247, 137, "Setup Wizard", 20, 0xc7c3f7, true);
        text(247, 178, std::string("This will install ImGui Studio ") + STUDIO_SETUP_VERSION + " on your computer.",
             15, colors::text, false, 221);
        text(247, 236, "A visual designer and development environment for Dear ImGui.", 15, colors::text, false, 221);
        panel(246, 318, 133, 33, 0x47277c, 16);
        text(263, 326, std::string("Version ") + STUDIO_SETUP_VERSION, 15, colors::text, true);
#ifdef __APPLE__
        icon(248, 370, iconDesktopExport, 25);
        text(284, 374, "macOS", 14, colors::muted);
#else
        icon(248, 370, iconScreen, 25);
        text(284, 374, "Linux", 14, colors::muted);
#endif
    }

    void license() {
        heading(iconFileText, "License Agreement", "Please read the following license agreement carefully.");
        panel(22, 121, 452, 166, colors::field, 10, colors::outline);
        cursor(33, 130);
        ImGui::BeginChild("##mit", {429, 150});
        ImGui::PushTextWrapPos();
        ImGui::TextUnformatted(license_.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
        check(26, 298, "I accept the terms of the License Agreement", accepted);
        icon(31, 343, iconDiagnosticInfo, 22);
        text(63, 337, "Third-party licenses (local)", 14, colors::text, true);
        if (button(63, 360, 168, "View complete notices", false, true, 26)) ImGui::OpenPopup("Licenses");
        if (ImGui::BeginPopupModal("Licenses", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::BeginChild("##notice-files", {137, 245});
            const auto directory = assets_ / "Licenses";
            for (const auto& entry : fs::directory_iterator(directory)) {
                if (!entry.is_regular_file()) continue;
                if (ImGui::Selectable(entry.path().filename().c_str()))
                    notice_ = readText(entry.path());
            }
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("##notice-text", {286, 245});
            ImGui::TextWrapped("%s", notice_.c_str());
            ImGui::EndChild();
            if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    void components() {
        heading(iconLayers, "Select Components", "Choose the components you want to install.");
        panel(22, 118, 452, 205, colors::field, 10, colors::outline);
        icon(43, 134, iconLibraryFile, 33);
        text(101, 130, "ImGui Studio (required)", 16, colors::text, true);
        text(101, 154, "Core application, Designer, IDE and Marketplace", 13);
        text(379, 134, sizeText(payload_.bytes(false)), 12, colors::muted);
        draw_->AddLine(at(37, 177), at(458, 177), color(colors::outline));
        check(45, 197, "Sample Projects", samples);
        icon(74, 229, iconCode, 25);
        text(109, 232, "Examples for projects and widgets", 13, colors::muted);
        text(379, 210, sizeText(payload_.bytes(true) - payload_.bytes(false)), 12, colors::muted);
        icon(27, 343, iconDiagnosticInfo, 22);
        text(63, 341, "Estimated installed size: " + sizeText(payload_.bytes(samples)), 15, colors::text, true);
        text(63, 364, "The size is estimated and may vary.", 12, colors::muted);
    }

    void location() {
        heading(iconFolder, "Installation Location", "Choose where to install ImGui Studio.");
        panel(33, 138, 430, 43, colors::field, 8, colors::outline);
        cursor(44, 145);
        ImGui::SetNextItemWidth(352);
        ImGui::InputText("##destination", destination_.data(), destination_.size());
        if (button(406, 139, 57, "##browse", false)) {
            std::error_code error;
            browse_ = fs::path(destination_.data()).parent_path();
            if (!fs::is_directory(browse_, error)) browse_ = defaultDestination().parent_path();
            ImGui::OpenPopup("Choose folder");
        }
        icon(422, 149, iconFolder, 22);
        if (ImGui::BeginPopupModal("Choose folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped("%s", browse_.c_str());
            if (ImGui::Button("Parent") && browse_.has_parent_path()) browse_ = browse_.parent_path();
            ImGui::BeginChild("##directories", {416, 216});
            std::error_code error;
            for (fs::directory_iterator it(browse_, error), end; !error && it != end; it.increment(error)) {
                if (!it->is_directory(error)) { error.clear(); continue; }
                auto filename = it->path().filename().string();
                if (filename.starts_with('.')) continue;
                if (ImGui::Selectable(filename.c_str())) { browse_ = it->path(); break; }
            }
            ImGui::EndChild();
            if (ImGui::Button("Choose this location")) {
                try {
                    const auto name = fs::path(destination_.data()).filename();
                    setDestination(browse_ / (name.empty() ? defaultDestination().filename() : name));
                    ImGui::CloseCurrentPopup();
                } catch (const std::exception& error) { message_ = error.what(); }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        icon(41, 200, iconLibraryFile, 24);
        text(80, 203, "Space required: " + sizeText(payload_.bytes(samples)));
        std::error_code error;
        const auto space = fs::space(fs::path(destination_.data()).parent_path(), error);
        const bool enough = !error && space.available >= payload_.bytes(samples);
        if (enough) drawCheck(at(53, 246), 20, color(colors::success));
        else icon(43, 236, iconDiagnosticInfo, 20);
        text(80, 237, error ? "Space available: unknown" : "Space available: " + sizeText(space.available));
        panel(44, 283, 20, 20, colors::primary, 10);
        panel(51, 290, 6, 6, colors::text, 3);
        text(80, 286, "Install only for me", 14);
        if (!message_.empty()) text(34, 330, message_, 13, 0xffa1a5, false, 425);
    }

    void progress() {
        heading(iconDownload, "Installing ImGui Studio", "Please wait while Setup installs ImGui Studio on your computer.");
        aurora(19, 129, 458, 186, true);
        Progress state;
        {
            std::lock_guard lock(stateMutex_);
            state = progress_;
        }
        text(28, 321, "Installing components…", 15, colors::text, true);
        draw_->PushClipRect(at(26, 348), at(473, 372), true);
        text(28, 348, state.file.empty() ? "Preparing files…" : "Copying: " + state.file, 13, colors::muted);
        draw_->PopClipRect();
        const unsigned percent = state.total ? static_cast<unsigned>(100 * state.copied / state.total) : 0;
        panel(28, 375, 382, 17, colors::field, 8, colors::outline);
        if (percent) panel(29, 376, 380 * percent / 100.0f, 15, 0x9854fa, 7);
        text(425, 376, std::to_string(percent) + "%", 14);
    }

    void finish() {
        aurora(1, captionHeight, 180, pageHeight, false);
        drawReadyBadge();
        text(242, 70, "ImGui Studio is ready!", 21, colors::text, true);
        text(193, 121, std::string("ImGui Studio ") + STUDIO_SETUP_VERSION + " was installed in:", 14);
        text(193, 148, completedPath_.string(), 13, colors::muted, false, 276);
        drawCheck(at(205, 202), 20, color(colors::success));
        text(228, 195, "Application installed successfully", 13);
        drawCheck(at(205, 234), 20, color(colors::success));
        text(228, 227, "Marketplace included", 13);
        if (samples) {
            drawCheck(at(205, 267), 20, color(colors::success));
            text(228, 260, "Sample projects included", 13);
        }
        check(192, 307, "Launch ImGui Studio", launchEditor);
        if (!message_.empty()) text(192, 356, message_, 13, 0xffa1a5, false, 280);
    }

    void actions() {
        if (page == Page::Welcome) {
            if (button(245, footerY, 106, "Cancel", false)) close();
            if (button(365, footerY, 112, "Next  ›", true)) next();
        } else if (page == Page::Progress) {
            if (button(354, footerY, 121, "Cancel", false)) close();
        } else if (page == Page::Finish) {
            if (button(354, footerY, 121, "Finish", true)) next();
        } else {
            if (button(226, footerY, 113, "‹  Back", false)) {
                message_.clear();
                page = static_cast<Page>(static_cast<int>(page) - 1);
            }
            const auto name = page == Page::Location ? "Install  ›" : "Next  ›";
            if (button(354, footerY, 121, name, true, page != Page::License || accepted)) next();
        }
    }

    void start() {
        page = Page::Progress;
        completedPath_ = fs::path(destination_.data());
        const auto destination = completedPath_;
        const bool selected = samples;
        message_.clear();
        {
            std::lock_guard lock(stateMutex_);
            progress_ = {0, payload_.bytes(selected), {}};
            error_.clear();
            done_ = false;
        }
        worker_ = std::jthread([this, destination, selected](std::stop_token stop) {
            std::string error;
            try {
                install(payload_, destination, selected, stop, [this](Progress progress) {
                    std::lock_guard lock(stateMutex_);
                    progress_ = std::move(progress);
                });
            } catch (const std::exception& problem) { error = problem.what(); }
            std::lock_guard lock(stateMutex_);
            error_ = std::move(error);
            done_ = true;
        });
    }

    SDL_Window* window_;
    SDL_Renderer* renderer_;
    Payload payload_;
    fs::path assets_, browse_, completedPath_;
    Texture logo_, mark_;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> readyBadge_{nullptr, SDL_DestroyTexture};
    int badgeWidth_{}, badgeHeight_{};
    ImFont *body_{}, *bold_{}, *icons_{};
    ImVec2 origin_{};
    ImDrawList* draw_{};
    std::array<char, 2048> destination_{};
    std::string license_, notice_, message_;
    std::mutex stateMutex_;
    Progress progress_;
    std::string error_;
    bool done_{};
    std::jthread worker_;
};

SDL_HitTestResult hitTest(SDL_Window*, const SDL_Point* point, void* context) {
    return static_cast<Wizard*>(context)->isDraggable(*point) ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
}

void saveCapture(SDL_Renderer* renderer, const fs::path& path) {
    int width{}, height{};
    SDL_GetRendererOutputSize(renderer, &width, &height);
    Texture::Surface image(SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888), SDL_FreeSurface);
    if (!image || SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_ARGB8888, image->pixels, image->pitch) != 0 ||
        SDL_SaveBMP(image.get(), path.c_str()) != 0)
        throw std::runtime_error(SDL_GetError());
}

struct SDLContext {
    SDLContext() {
        SDL_SetMainReady();
        SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) throw std::runtime_error(SDL_GetError());
    }
    ~SDLContext() { SDL_Quit(); }
};

struct GuiRuntime {
    GuiRuntime(SDL_Window* window, SDL_Renderer* renderer) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();
        auto& style = ImGui::GetStyle();
        style.FrameRounding = 8;
        style.FrameBorderSize = 1;
        style.PopupRounding = 10;
        style.ScrollbarSize = 7;
        style.ScrollbarRounding = 5;
        style.FramePadding = {8, 6};
        style.Colors[ImGuiCol_Text] = shade(colors::text);
        style.Colors[ImGuiCol_FrameBg] = shade(colors::field);
        style.Colors[ImGuiCol_Border] = shade(colors::outline);
        style.Colors[ImGuiCol_CheckMark] = shade(colors::text);
        style.Colors[ImGuiCol_ScrollbarGrab] = shade(0x626b99);
        ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer2_Init(renderer);
    }
    ~GuiRuntime() {
        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
    }
};
}
}

int main(int argc, char** argv) {
    using namespace setup;
    using namespace setup::portable;
    try {
        const auto base = executablePath().parent_path();
#ifdef __APPLE__
        const auto assets = base.parent_path() / "Resources/SetupAssets";
        const auto payload = assets.parent_path() / "Payload/ImGui Studio.app";
#else
        const auto assets = base / "SetupAssets";
        const auto payload = base / "Payload";
#endif
        fs::path capture;
        if (argc == 3 && std::string_view(argv[1]) == "--verify") {
            capture = fs::canonical(argv[2]);
            if (!fs::is_directory(capture)) throw std::runtime_error("The capture directory must already exist.");
        } else if (argc != 1) {
            throw std::runtime_error("Usage: ImGui Studio Setup [--verify capture-directory]");
        }
        auto source = inspectPayload(payload);
        const SDLContext sdl;
        const auto createWindow = [] {
            return std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>(
                SDL_CreateWindow("ImGui Studio Setup", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                 width, height, SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALLOW_HIGHDPI), SDL_DestroyWindow);
        };
        const auto createRenderer = [](SDL_Window* target) {
            return std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(
                target ? SDL_CreateRenderer(target, -1, SDL_RENDERER_SOFTWARE) : nullptr, SDL_DestroyRenderer);
        };
        auto window = createWindow();
        auto renderer = createRenderer(window.get());
#ifdef __linux__
        // SDL2's Wayland backend may lack a window framebuffer for the software renderer.
        // XWayland still runs this ELF natively when the compositor offers X11 compatibility.
        const auto video = SDL_GetCurrentVideoDriver();
        const auto* display = SDL_getenv("DISPLAY");
        if (!renderer && video && std::string_view(video) == "wayland" &&
            !SDL_getenv("SDL_VIDEODRIVER") && display && *display) {
            window.reset();
            SDL_VideoQuit();
            if (SDL_VideoInit("x11") == 0) {
                window = createWindow();
                renderer = createRenderer(window.get());
            }
        }
#endif
        if (!renderer) throw std::runtime_error(SDL_GetError());
        SDL_RendererInfo driver{};
        SDL_GetRendererInfo(renderer.get(), &driver);
        if (!(driver.flags & SDL_RENDERER_SOFTWARE)) throw std::runtime_error("Setup must use the software renderer.");
        std::printf("Setup platform %s, renderer %s\n", SDL_GetCurrentVideoDriver(), driver.name);
        const GuiRuntime gui(window.get(), renderer.get());
        Wizard wizard(window.get(), renderer.get(), assets, std::move(source));
        if (SDL_SetWindowHitTest(window.get(), hitTest, &wizard) != 0)
            std::fprintf(stderr, "The window manager does not provide custom drag hit testing.\n");
        if (!capture.empty()) {
            wizard.setDestination(capture / "Installed café");
            wizard.launchEditor = false;
        }
        int expected{};
        const auto started = SDL_GetTicks64();
        while (wizard.running) {
            SDL_Event event{};
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL2_ProcessEvent(&event);
                if (event.type == SDL_QUIT) wizard.close();
                if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE) wizard.close();
            }
            ImGui_ImplSDLRenderer2_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            if (capture.empty() || expected > static_cast<int>(Page::Progress)) wizard.poll();
            if (!capture.empty() && !wizard.failure().empty())
                throw std::runtime_error(wizard.failure());
            wizard.render();
            ImGui::Render();
            SDL_SetRenderDrawColor(renderer.get(), 13, 17, 31, 255);
            SDL_RenderClear(renderer.get());
            ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer.get());
            if (!capture.empty() && static_cast<int>(wizard.page) == expected && SDL_GetTicks64() - started > 180) {
                saveCapture(renderer.get(), capture / (std::string(pageFiles[expected]) + ".bmp"));
                if (wizard.page == Page::License) wizard.accepted = true;
                if (wizard.page != Page::Progress) wizard.next();
                ++expected;
            }
            SDL_RenderPresent(renderer.get());
            if (!capture.empty() && SDL_GetTicks64() - started > 15000)
                throw std::runtime_error("The installer did not complete the graphical exercise.");
            SDL_Delay(16);
        }
        SDL_SetWindowHitTest(window.get(), nullptr, nullptr);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "ImGui Studio Setup: %s\n", error.what());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ImGui Studio Setup", error.what(), nullptr);
        return 1;
    }
}

