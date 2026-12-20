// PathFormats - copy the current selection (or folder) as text in several
// path formats. Built on pulse/app.hpp so the whole plugin stays inside the
// DLL; only the public C ABI is used.
//
// Menu (right-click a file, folder, or empty space):
//   Copy path
//     正斜杠            E:/A_software/Pulse/SDK
//     双反斜杠          E:\\A_software\\Pulse\\SDK
//     带引号            "E:\A_software\Pulse\SDK"
//     Git Bash          /e/A_software/Pulse/SDK
//     WSL               /mnt/e/A_software/Pulse/SDK
//     Windows 原样      E:\A_software\Pulse\SDK
#include <pulse/app.hpp>

#include <windows.h>

#include <cctype>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

using namespace pulse::sdk;

namespace {

enum class PathFormat { ForwardSlash, EscapedBackslash, Quoted, GitBash, Wsl, Native };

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

std::string FormatOne(const std::string& raw, PathFormat format) {
    const std::string path = StripExtendedPrefix(raw);
    if (IsVirtualPath(path)) return path;  // pulse:device: / pulse:vfs: are not file paths

    switch (format) {
    case PathFormat::Native:
        return path;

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

std::string BuildText(const Selection& selection, PathFormat format) {
    std::string out;
    auto add = [&](const std::string& path) {
        if (path.empty()) return;
        if (!out.empty()) out += "\r\n";
        out += FormatOne(path, format);
    };
    if (selection.Empty()) {
        add(selection.directory);
    } else {
        for (const auto& item : selection.items) add(item.path);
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
        const LocalText group = Tr("路径格式", "路徑格式", "Path formats");

        AddCommand("copy.forward", Tr("正斜杠（/）", "正斜線（/）", "Forward slashes (/)"),
                   PathFormat::ForwardSlash, group);
        AddCommand("copy.escaped", Tr("双反斜杠（\\\\）", "雙反斜線（\\\\）", "Escaped backslashes (\\\\)"),
                   PathFormat::EscapedBackslash, group);
        AddCommand("copy.quoted", Tr("带引号（\"...\"）", "帶引號（\"...\"）", "Quoted (\"...\")"),
                   PathFormat::Quoted, group);
        AddCommand("copy.gitbash", Tr("Git Bash（/e/...）", "Git Bash（/e/...）", "Git Bash (/e/...)"),
                   PathFormat::GitBash, group);
        AddCommand("copy.wsl", Tr("WSL（/mnt/e/...）", "WSL（/mnt/e/...）", "WSL (/mnt/e/...)"),
                   PathFormat::Wsl, group);
        AddCommand("copy.native", Tr("Windows 原样", "Windows 原樣", "Windows as-is"),
                   PathFormat::Native, group);
        return PULSE_OK;
    }

private:
    void AddCommand(const char* id, LocalText title, PathFormat format, LocalText group) {
        auto run = [this, format](const Selection& selection) { CopySelection(selection, format); };
        // The grouped submenu needs PULSE_COMMAND_GROUP_SUBMENU; a host that
        // refuses it still gets the flat group.
        if (Command(id, title).Anything(0, 4096).Background().Group(group, true).Icon(PULSE_ICON_PATH).Run(run) != PULSE_OK)
            Command(id, title).Anything(0, 4096).Background().Group(group, false).Icon(PULSE_ICON_PATH).Run(run);
    }

    void CopySelection(const Selection& selection, PathFormat format) {
        const std::string text = BuildText(selection, format);
        if (text.empty()) return;
        if (SetClipboardUtf8(text))
            Toast(Text(Tr("已复制路径", "已複製路徑", "Path copied")), Tone::Success);
        else
            Toast(Text(Tr("无法写入剪贴板", "無法寫入剪貼簿", "Could not copy to the clipboard")), Tone::Error);
    }
};

PULSE_APP(PathFormats)
