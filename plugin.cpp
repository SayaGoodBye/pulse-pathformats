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
                .Icon(icon_id_).Run(run) != PULSE_OK)
            Command(id, title).Anything(0, 4096).Background().Group(group_, false)
                .Icon(icon_id_).Run(run);
#else
        if (Command(id, title).Anything(0, 4096).Background().Group(group_, true).GroupIcon(group_icon_id_)
                .Icon(icon_id_).Run(run) != PULSE_OK)
            Command(id, title).Anything(0, 4096).Background().Group(group_, false).GroupIcon(group_icon_id_)
                .Icon(icon_id_).Run(run);
#endif
    }

    // Two slashes read better than a link ring at the 16 px used by menu rows.
    void RegisterIcons() {
        icon_id_ = PULSE_ICON_PATH;
        group_icon_id_ = PULSE_ICON_PATH;
        auto* icons = Icons();
        if (!icons || !icons->Available()) return;
        const PulseIconsV1& table = icons->TableV1();

        // Menu rows keep the slash pair.
        static constexpr char kBack[] = "M2.5 4 L6 12";
        static constexpr char kForward[] = "M10 12 L13.5 4";
        const PulseIconLayer row_layers[] = {
            {sizeof(PulseIconLayer), PULSE_ICON_DRAW_STROKE, {kBack, sizeof(kBack) - 1},
             PULSE_ICON_COLOR_INHERIT, 0, 1600, 0},
            {sizeof(PulseIconLayer), PULSE_ICON_DRAW_STROKE, {kForward, sizeof(kForward) - 1},
             PULSE_ICON_COLOR_INHERIT, 0, 1600, 0},
        };
        const PulseIconDescriptor row_icon{sizeof(PulseIconDescriptor), 16000, {"slashes", 7},
                                           row_layers, 2, 0};
        if (icon_reg_.Register(table, row_icon) == PULSE_OK) icon_id_ = icon_reg_.Id();

        // The submenu header uses two parallel backslashes.
        static constexpr char kLeft[] = "M4.5 4 L8.5 12";
        static constexpr char kRight[] = "M9.5 4 L13.5 12";
        const PulseIconLayer group_layers[] = {
            {sizeof(PulseIconLayer), PULSE_ICON_DRAW_STROKE, {kLeft, sizeof(kLeft) - 1},
             PULSE_ICON_COLOR_INHERIT, 0, 1600, 0},
            {sizeof(PulseIconLayer), PULSE_ICON_DRAW_STROKE, {kRight, sizeof(kRight) - 1},
             PULSE_ICON_COLOR_INHERIT, 0, 1600, 0},
        };
        const PulseIconDescriptor group_icon{sizeof(PulseIconDescriptor), 16000, {"backslashes", 11},
                                             group_layers, 2, 0};
        if (group_reg_.Register(table, group_icon) == PULSE_OK) group_icon_id_ = group_reg_.Id();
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
    uint32_t icon_id_ = PULSE_ICON_PATH;
    uint32_t group_icon_id_ = PULSE_ICON_PATH;
    IconRegistration icon_reg_;
    IconRegistration group_reg_;
    bool commands_registered_ = false;
};

PULSE_APP(PathFormats)
