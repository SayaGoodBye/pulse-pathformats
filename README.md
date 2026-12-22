# PathFormats

Pulse 原生扩展：把当前选择（或空白处的当前目录）按指定格式复制为文本。

右键文件、文件夹或空白处 →「路径格式」子菜单：

| 项 | 输出示例 |
|---|---|
| 正斜杠（/） | `E:/A_software/Pulse/SDK` |
| 双反斜杠（\\\\） | `E:\\A_software\\Pulse\\SDK` |
| 带引号（"..."） | `"E:\A_software\Pulse\SDK"` |
| Git Bash（/e/...） | `/e/A_software/Pulse/SDK` |
| WSL（/mnt/e/...） | `/mnt/e/A_software/Pulse/SDK` |
| Windows 原样 | `E:\A_software\Pulse\SDK` |
| 文件名 | `SDK` |

多选时每行一个（路径或文件名）；空白处使用当前目录；`pulse:device:` / `pulse:vfs:` 虚拟路径原样复制，文件名项会跳过它们；剪贴板走 Win32 `CF_UNICODETEXT`。

## 菜单显隐与顺序

设置 → 扩展 → 路径格式：

- **右键菜单命令**：逐项选择「显示 / 隐藏」，立即生效。
- **菜单顺序**：为每一项选择 1–7 的位置，相同位置按默认顺序排列；修改后重启 Pulse 生效。

子菜单标题的图标是两条平行反斜杠，菜单项自身用双斜线；两者都是运行时自绘。1.0.63 的 preview3 SDK 没有 `GroupIcon` 时组标题会显示宿主默认图标。

## 仓库结构

```
.
├─ .github/workflows/build.yml   # 云端 MSVC 构建并打包 .pulse-ext
├─ CMakeLists.txt
├─ manifest.json                 # id: com.sayagoodbye.pathformats
├─ plugin.cpp
└─ README.md
```

## 构建（不需要本机编译器）

推送到 GitHub 后，`Build Pulse plugin` 工作流在 `windows-latest` 上：

1. 分别克隆 Pulse `v1.0.64`（preview3，供 1.0.63）与 `v1.0.65`（SDK 1.0.0）
2. 用 VS 2022 生成器编译 x64 DLL
3. `native-manifest` → `pack` → `verify`
4. 上传两个 artifact：`com.sayagoodbye.pathformats-preview3`（1.0.63）与 `com.sayagoodbye.pathformats`（1.0.65+）

也可以手动 `workflow_dispatch` 触发。产物标记与宿主匹配：1.0.63 只接受 preview3（`3`），1.0.65 用 SDK 1.0.0（`0`）。菜单组图标只有 1.0.65 构建包含；preview3 构建会自动省略。

## 安装到 Pulse

下载 artifact 后在本机执行（只需要 Python）：

```powershell
cd E:/A_software/Pulse/SDK/_preview3/sdk-root
python tools/extensions/pulse_ext.py --json verify <artifact>/com.sayagoodbye.pathformats.pulse-ext
python tools/extensions/pulse_ext.py --json install <artifact>/com.sayagoodbye.pathformats.pulse-ext --allow-native --accept-capabilities
python tools/extensions/pulse_ext.py --json enable com.sayagoodbye.pathformats --allow-native
```

省略 `--store` 时写入 `%LOCALAPPDATA%\Pulse\extensions`。首次安装默认禁用，`enable` 后重启 Pulse 生效。

## 本机构建（可选）

需要 Visual Studio 2022 Build Tools、CMake 3.25+、Ninja、Windows SDK：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DPULSE_SDK_INCLUDE=E:/A_software/Pulse/SDK/_preview3/sdk-root/sdk/native/include
cmake --build build
```

升级到 Pulse 1.0.65+ 后把 `PULSE_SDK_INCLUDE` 换成 `E:/A_software/Pulse/SDK/sdk/native/include` 重新编译即可。
