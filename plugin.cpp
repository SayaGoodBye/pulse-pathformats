// PathFormats - copy the current selection (or folder) as text in several
// formats. Built on pulse/app.hpp so the whole plugin stays inside the DLL;
// only the public C ABI is used.
//
// Menu (right-click a file, folder, or empty space):
//   Path formats
//     Forward slashes   E:/A_software/Pulse/SDK
//     Escaped           E:\\A_software\\Pulse\\SDK
//     Quoted            "E:\A_software\Pulse\SDK"
//     Git Bash          /e/A_software/Pulse/SDK
//     WSL               /mnt/e/A_software/Pulse/SDK
//     Windows as-is     E:\A_software\Pulse\SDK
//     File name         SDK
//
// Several items copy one line each. Settings > Extensions > Path formats picks
// every row's place in that submenu; a new order applies after Pulse restarts.
#include <pulse/app.hpp>
#include <pulse/kit.hpp>

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

using namespace pulse::sdk;

// Pulse 1.0.63 ships the preview-3 headers, whose command builder has no group
// icon; 1.0.65 (SDK 1.0.0) added it. One source builds against both.
#if defined(PULSE_SDK_PREVIEW) && PULSE_SDK_PREVIEW == 3
#define PULSE_PLUGIN_NO_GROUP_ICON 1
#endif

namespace {

enum class PathFormat { ForwardSlash, EscapedBackslash, Quoted, GitBash, Wsl, Native, FileName };

constexpr int kFormatCount = 7;

bool IsVirtualPath(const std::string& path) {
    return path.rfind("pulse:", 0) == 0;
}

bool IsDrivePath(const std::string& path) {
    return path.size() >= 3 && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':' &&
           (path[2] == '\\' || path[2] == '/');
}

// The host hands selection paths to plugins in extended-length form
// (\\?\E:\..., \\?\UNC\server\share). Copy them in the form users type.
std::string StripExtendedPrefix(const std::string& path) {
    if (path.rfind("\\\\?\\UNC\\", 0) == 0) return "\\\\" + path.substr(8);
    if (path.rfind("\\\\?\\", 0) == 0 && IsDrivePath(path.substr(4))) return path.substr(4);
    return path;
}

std::string BaseName(const std::string& path) {
    std::string trimmed = path;
    while (!trimmed.empty() && (trimmed.back() == '\\' || trimmed.back() == '/')) trimmed.pop_back();
    const auto slash = trimmed.find_last_of("\\/");
    return slash == std::string::npos ? trimmed : trimmed.substr(slash + 1);
}

std::string FormatOne(const std::string& raw, const std::string& name, PathFormat format) {
    const std::string path = StripExtendedPrefix(raw);
    if (IsVirtualPath(path)) return format == PathFormat::FileName ? std::string() : path;

    switch (format) {
    case PathFormat::Native:
        return path;

    case PathFormat::FileName:
        return name.empty() ? BaseName(path) : name;

    case PathFormat::ForwardSlash: {
        std::string out = path;
        for (char& c : out) if (c == '\\') c = '/';
        return out;
    }

    case PathFormat::EscapedBackslash: {
        std::string out;
        out.reserve(path.size() * 2);
        for (char c : path) {
            if (c == '\\') out += "\\\\";
            else out += c;
        }
        return out;
    }

    case PathFormat::Quoted: {
        std::string out = "\"";
        out += path;
        // A backslash right before the closing quote must be doubled.
        if (!path.empty() && path.back() == '\\') out += '\\';
        out += '"';
        return out;
    }

    case PathFormat::GitBash: {
        if (IsDrivePath(path)) {
            std::string out = "/";
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(path[0])));
            for (std::size_t i = 2; i < path.size(); ++i) {
                const char c = path[i];
                out += (c == '\\') ? '/' : c;
            }
            return out;
        }
        std::string out = path;
        for (char& c : out) if (c == '\\') c = '/';
        return out;
    }

    case PathFormat::Wsl: {
        if (IsDrivePath(path)) {
            std::string out = "/mnt/";
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(path[0])));
            for (std::size_t i = 2; i < path.size(); ++i) {
                const char c = path[i];
                out += (c == '\\') ? '/' : c;
            }
            return out;
        }
        std::string out = path;
        for (char& c : out) if (c == '\\') c = '/';
        return out;
    }
    }
    return path;
}

// Every selected item becomes one line; the empty selection copies the folder
// the menu was opened in.
std::string BuildText(const Selection& selection, PathFormat format) {
    std::string out;
    auto add = [&](const std::string& path, const std::string& name) {
        const std::string text = FormatOne(path, name, format);
        if (text.empty()) return;
        if (!out.empty()) out += "\r\n";
        out += text;
    };
    if (selection.Empty()) {
        add(selection.directory, BaseName(selection.directory));
    } else {
        for (const auto& item : selection.items) add(item.path, item.name);
    }
    return out;
}

bool SetClipboardUtf8(const std::string& utf8) {
    if (utf8.empty()) return false;
    const int bytes = static_cast<int>(utf8.size());
    const int wide_length = ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), bytes, nullptr, 0);
    if (wide_length <= 0) return false;
    std::wstring wide(static_cast<size_t>(wide_length), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), bytes, wide.data(), wide_length);

    for (int attempt = 0; attempt < 5; ++attempt) {
        if (!::OpenClipboard(nullptr)) {
            ::Sleep(10);
            continue;
        }
        ::EmptyClipboard();
        const std::size_t bytes_needed = (wide.size() + 1) * sizeof(wchar_t);
        HGLOBAL block = ::GlobalAlloc(GMEM_MOVEABLE, bytes_needed);
        if (!block) {
            ::CloseClipboard();
            return false;
        }
        void* target = ::GlobalLock(block);
        if (!target) {
            ::GlobalFree(block);
            ::CloseClipboard();
            return false;
        }
        std::memcpy(target, wide.c_str(), bytes_needed);
        ::GlobalUnlock(block);
        if (!::SetClipboardData(CF_UNICODETEXT, block)) {
            ::GlobalFree(block);
            ::CloseClipboard();
            return false;
        }
        ::CloseClipboard();
        return true;
    }
    return false;
}

}  // namespace

class PathFormats : public App {
public:
    using App::App;

    LocalText Name() const override { return Tr("路径格式", "路徑格式", "Path formats"); }

    PulseStatus OnStart() override {
        group_ = Tr("路径格式", "路徑格式", "Path formats");
        RegisterIcons();

        // Settings load asynchronously on first start; register the menu once
        // the saved order is readable so it matches what the page shows.
        if (Settings().Ready() || !Settings().Available()) {
            RegisterCommands();
        } else {
            Settings().OnReady([this] { RegisterCommands(); });
        }

        (void)SettingsPage(SettingsPageSpec{
            Name(),
            [this] { return SettingsTree(); },
            PositionDefaults(),
            {},
        });
        // Toggling a menu row rewrites its setting; apply visibility at once.
        Settings().OnChanged([this] { ApplyVisibility(); });
        return PULSE_OK;
    }

private:
    struct Entry {
        const char* id;
        const char* pos_key;
        LocalText title;
        PathFormat format;
        int default_pos;
    };

    std::vector<Entry> Entries() const {
        return {
            {"copy.forward", "pos.forward", Tr("正斜杠（/）", "正斜線（/）", "Forward slashes (/)"),
             PathFormat::ForwardSlash, 0},
            {"copy.escaped", "pos.escaped", Tr("双反斜杠（\\\\）", "雙反斜線（\\\\）", "Escaped backslashes (\\\\)"),
             PathFormat::EscapedBackslash, 1},
            {"copy.quoted", "pos.quoted", Tr("带引号（\"...\"）", "帶引號（\"...\"）", "Quoted (\"...\")"),
             PathFormat::Quoted, 2},
            {"copy.gitbash", "pos.gitbash", Tr("Git Bash（/e/...）", "Git Bash（/e/...）", "Git Bash (/e/...)"),
             PathFormat::GitBash, 3},
            {"copy.wsl", "pos.wsl", Tr("WSL（/mnt/e/...）", "WSL（/mnt/e/...）", "WSL (/mnt/e/...)"),
             PathFormat::Wsl, 4},
            {"copy.native", "pos.native", Tr("Windows 原样", "Windows 原樣", "Windows as-is"),
             PathFormat::Native, 5},
            {"copy.filename", "pos.filename", Tr("文件名", "檔名", "File name"),
             PathFormat::FileName, 6},
        };
    }

    std::vector<std::pair<std::string, std::string>> PositionDefaults() const {
        std::vector<std::pair<std::string, std::string>> keys;
        for (const auto& entry : Entries()) {
            keys.emplace_back(entry.pos_key, std::to_string(entry.default_pos));
            keys.emplace_back(VisKey(entry.id), "0");
        }
        return keys;
    }

    static std::string VisKey(const char* id) { return std::string("vis.") + id; }

    // 0 = shown, 1 = hidden.
    bool RowHidden(const char* id) { return Settings().GetInt(VisKey(id), 0) != 0; }

    void ApplyVisibility() {
        if (!commands_registered_) return;
        for (const auto& entry : Entries()) {
            if (CommandHandle* handle = FindCommand(entry.id)) handle->SetHidden(RowHidden(entry.id));
        }
    }

    int Position(const char* key, int fallback) {
        const int64_t value = Settings().GetInt(key, fallback);
        return static_cast<int>(std::clamp<int64_t>(value, 0, kFormatCount - 1));
    }

    void RegisterCommands() {
        if (commands_registered_) return;
        commands_registered_ = true;
        auto entries = Entries();
        std::stable_sort(entries.begin(), entries.end(), [this](const Entry& a, const Entry& b) {
            return Position(a.pos_key, a.default_pos) < Position(b.pos_key, b.default_pos);
        });
        for (const auto& entry : entries) AddCommand(entry.id, entry.title, entry.format);
        ApplyVisibility();
    }

    void AddCommand(const char* id, LocalText title, PathFormat format) {
        auto run = [this, format](const Selection& selection) { CopySelection(selection, format); };
        // The grouped submenu needs PULSE_COMMAND_GROUP_SUBMENU; a host that
        // refuses it still gets the flat group.
#if defined(PULSE_PLUGIN_NO_GROUP_ICON)
        if (Command(id, title).Anything(0, 4096).Background().Group(group_, true)
                .Icon(IconFor(format)).Run(run) != PULSE_OK)
            Command(id, title).Anything(0, 4096).Background().Group(group_, false)
                .Icon(IconFor(format)).Run(run);
#else
        if (Command(id, title).Anything(0, 4096).Background().Group(group_, true).GroupIcon(group_icon_id_)
                .Icon(IconFor(format)).Run(run) != PULSE_OK)
            Command(id, title).Anything(0, 4096).Background().Group(group_, false).GroupIcon(group_icon_id_)
                .Icon(IconFor(format)).Run(run);
#endif
    }

    struct IconLayerSpec {
        const char* path;
        uint32_t flags;
        int stroke_milli;
    };

    static constexpr std::size_t Index(PathFormat format) noexcept {
        return static_cast<std::size_t>(format);
    }

    // Each item gets a glyph that matches what it writes; the host's link icon
    // stays the fallback when the icons interface is unavailable.
    void RegisterIcons() {
        icon_ids_.fill(PULSE_ICON_PATH);
        group_icon_id_ = PULSE_ICON_PATH;
        auto* icons = Icons();
        if (!icons || !icons->Available()) return;

        static const IconLayerSpec kGroup[] = {
            {"M4.5 4 L8.5 12", PULSE_ICON_DRAW_STROKE, 1600},
            {"M9.5 4 L13.5 12", PULSE_ICON_DRAW_STROKE, 1600}};
        group_icon_id_ = RegisterIcon(*icons, group_reg_, "backslashes", kGroup, 2);
        icon_ids_[Index(PathFormat::EscapedBackslash)] = group_icon_id_;

        static const IconLayerSpec kForward[] = {{"M5 13 L11 3", PULSE_ICON_DRAW_STROKE, 1500}};
        icon_ids_[Index(PathFormat::ForwardSlash)] =
            RegisterIcon(*icons, icon_regs_[0], "slash-forward", kForward, 1);
        static const IconLayerSpec kNative[] = {{"M5 3 L11 13", PULSE_ICON_DRAW_STROKE, 1500}};
        icon_ids_[Index(PathFormat::Native)] =
            RegisterIcon(*icons, icon_regs_[1], "slash-back", kNative, 1);
        static const IconLayerSpec kQuote[] = {
            {"M7.07 2.14 L5.47 2.74 L5.23 2.98 L4.75 3.22 L4.15 3.82 L4.03 3.82 L3.19 4.78 L3.19 4.90 L2.71 5.50 L2.47 5.99 L2.47 6.23 L2.11 6.83 L1.91 6.96 L1.66 7.47 L1.66 8.24 L1.53 8.37 L1.53 9.02 L1.66 9.14 L1.66 9.40 L1.40 9.91 L1.40 11.46 L2.04 12.74 L2.56 13.26 L3.58 13.77 L3.97 13.77 L4.10 13.90 L5.00 13.90 L5.13 13.77 L5.51 13.77 L6.28 13.38 L6.54 13.13 L6.67 13.13 L7.05 12.74 L7.05 12.61 L7.31 12.36 L7.57 11.84 L7.57 11.46 L7.70 11.33 L7.70 10.04 L7.57 9.91 L7.57 9.53 L7.31 9.02 L6.92 8.63 L6.92 8.50 L6.28 7.99 L5.51 7.60 L5.00 7.60 L4.87 7.47 L4.23 7.47 L3.97 7.60 L3.84 7.47 L3.84 7.09 L4.36 6.06 L5.23 5.38 L5.23 5.26 L6.67 4.18 L6.91 4.18 L7.64 3.82 L8.00 3.46 L8.12 3.22 L8.12 2.74 Z", PULSE_ICON_DRAW_FILL, 0},
            {"M13.96 2.10 L12.68 2.50 L12.44 2.50 L11.60 3.10 L11.48 3.10 L11.24 3.34 L11.12 3.34 L9.92 4.54 L9.92 4.66 L9.32 5.38 L8.84 6.35 L8.84 6.59 L8.72 6.71 L8.53 6.70 L8.27 7.22 L8.27 7.60 L8.14 7.73 L8.14 8.50 L8.01 8.63 L8.14 8.89 L8.14 9.53 L8.01 9.66 L8.01 10.04 L7.88 10.17 L7.88 11.20 L8.01 11.33 L8.01 11.71 L8.40 12.48 L9.30 13.38 L10.07 13.77 L10.58 13.77 L10.71 13.90 L11.48 13.90 L11.61 13.77 L12.00 13.77 L12.12 13.64 L12.38 13.64 L12.64 13.51 L13.67 12.61 L14.18 11.58 L14.18 10.94 L14.31 10.81 L14.31 10.56 L14.18 10.43 L14.18 9.79 L13.67 8.76 L13.02 8.12 L12.90 8.12 L12.38 7.73 L12.12 7.73 L12.00 7.60 L11.61 7.60 L11.48 7.47 L10.71 7.47 L10.58 7.60 L10.33 7.47 L10.33 7.22 L10.58 6.83 L10.58 6.57 L10.84 6.32 L11.24 5.86 L12.44 4.66 L12.80 4.54 L13.04 4.30 L14.48 3.58 L14.60 3.34 L14.60 2.62 Z", PULSE_ICON_DRAW_FILL, 0},
        };
        icon_ids_[Index(PathFormat::Quoted)] =
            RegisterIcon(*icons, icon_regs_[2], "quote", kQuote, 4);
        static const IconLayerSpec kDollar[] = {
            {"M11 5.5 C9 4 6 4 6 6.5 C6 9 10 9.5 10 11.5 C10 13 7 13 5.5 11.5",
             PULSE_ICON_DRAW_STROKE, 1500},
            {"M8 3 L8 14", PULSE_ICON_DRAW_STROKE, 1500}};
        icon_ids_[Index(PathFormat::GitBash)] =
            RegisterIcon(*icons, icon_regs_[3], "dollar", kDollar, 2);
        static const IconLayerSpec kPrompt[] = {
            {"M4 5 L8 8 L4 11", PULSE_ICON_DRAW_STROKE, 1500},
            {"M9 12 H12.5", PULSE_ICON_DRAW_STROKE, 1500}};
        icon_ids_[Index(PathFormat::Wsl)] =
            RegisterIcon(*icons, icon_regs_[4], "prompt", kPrompt, 2);
        static const IconLayerSpec kFile[] = {
            {"M4 2.5 H9 L12 5.5 V13.5 H4 Z", PULSE_ICON_DRAW_STROKE, 1500},
            {"M9 2.5 V5.5 H12", PULSE_ICON_DRAW_STROKE, 1500}};
        icon_ids_[Index(PathFormat::FileName)] =
            RegisterIcon(*icons, icon_regs_[5], "file", kFile, 2);
    }

    static uint32_t RegisterIcon(IconsClient& icons, IconRegistration& reg, const char* name,
                                 const IconLayerSpec* specs, std::size_t count) {
        std::vector<PulseIconLayer> layers;
        layers.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const char* path = specs[i].path;
            layers.push_back({sizeof(PulseIconLayer), specs[i].flags,
                              {path, static_cast<uint32_t>(std::strlen(path))},
                              PULSE_ICON_COLOR_INHERIT, 0,
                              static_cast<uint32_t>(specs[i].stroke_milli < 0 ? 0 : specs[i].stroke_milli),
                              0});
        }
        const PulseIconDescriptor descriptor{sizeof(PulseIconDescriptor), 16000,
                                             {name, static_cast<uint32_t>(std::strlen(name))},
                                             layers.data(), static_cast<uint32_t>(layers.size()), 0};
        return reg.Register(icons.TableV1(), descriptor) == PULSE_OK ? reg.Id() : PULSE_ICON_PATH;
    }

    uint32_t IconFor(PathFormat format) const {
        return icon_ids_[static_cast<std::size_t>(format)];
    }

    ModelTree SettingsTree() {
        using namespace kit;
        const std::vector<std::string> places = {"1", "2", "3", "4", "5", "6", "7"};
        const std::vector<std::string> states = {Text(Tr("显示", "顯示", "Shown")),
                                                 Text(Tr("隐藏", "隱藏", "Hidden"))};
        std::vector<ModelNode> toggles;
        std::vector<ModelNode> rows;
        for (const auto& entry : Entries()) {
            toggles.push_back(ChoiceRow(std::string("vis.") + entry.id, Text(entry.title), {},
                                        VisKey(entry.id), states, "icon:eye"));
            rows.push_back(ChoiceRow(std::string("row.") + entry.id, Text(entry.title), {}, entry.pos_key,
                                     places, "icon:path"));
        }
        return ModelTree(Page("page", {
            Section("commands", Text(Tr("右键菜单命令", "右鍵選單命令", "Context menu commands")),
                    std::move(toggles),
                    Text(Tr("逐项显示或隐藏；修改即时生效。", "逐項顯示或隱藏；修改即時生效。",
                            "Show or hide each item; changes apply immediately."))),
            Section("order", Text(Tr("菜单顺序", "選單順序", "Menu order")), std::move(rows),
                    Text(Tr("选择每项在右键菜单中的位置；相同位置按默认顺序排列。",
                            "選擇每項在右鍵選單中的位置；相同位置依預設順序排列。",
                            "Pick each item's place in the context menu; ties keep the default order."))),
            Section("apply", Text(Tr("生效", "生效", "Apply")), {
                Notice("restart", "informational",
                       Text(Tr("修改顺序后重启 Pulse 生效。", "修改順序後重新啟動 Pulse 生效。",
                               "Restart Pulse for a new order to take effect."))),
            }),
        }));
    }

    void CopySelection(const Selection& selection, PathFormat format) {
        const std::string text = BuildText(selection, format);
        if (text.empty()) return;
        const bool file_names = format == PathFormat::FileName;
        if (SetClipboardUtf8(text)) {
            Toast(Text(file_names ? Tr("已复制文件名", "已複製檔名", "File name copied")
                                  : Tr("已复制路径", "已複製路徑", "Path copied")),
                  Tone::Success);
        } else {
            Toast(Text(Tr("无法写入剪贴板", "無法寫入剪貼簿", "Could not copy to the clipboard")), Tone::Error);
        }
    }

    LocalText group_;
    uint32_t group_icon_id_ = PULSE_ICON_PATH;
    IconRegistration group_reg_;
    IconRegistration icon_regs_[6];
    std::array<uint32_t, 7> icon_ids_{};
    bool commands_registered_ = false;
};

PULSE_APP(PathFormats)
