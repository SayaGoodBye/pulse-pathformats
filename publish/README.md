# 上架材料 · Path formats

按 `jimmgreen/pulse-extensions` 的 CONTRIBUTING 准备，尚未提交 PR。

## 这里的文件

| 文件 | 用途 |
|---|---|
| `com.sayagoodbye.pathformats-1.0.0.pulse-ext` | 上传到 GitHub Release 的安装包（preview3 构建） |
| `com.sayagoodbye.pathformats-1.0.0.sig.json` | 清单的分离签名，与安装包同一 Release |
| `extension.json` | 提交到 `extensions/com.sayagoodbye.pathformats/extension.json` |
| `publisher.json` | 提交到 `publishers/d6b9e1e6….json`（首次发布） |

## 已核对的哈希

| 项 | 大小 | SHA-256 |
|---|---|---|
| 安装包 | 151451 | `308a2d858ef04e60f88135f0d777d29f56946dce1c7c4872c067d555eb3913cd` |
| 签名 | 936 | `f5eed1a7087364a609cf1eb1a3d8d2ea6a0ab8b08979caf926d15cdfd68c1460` |
| 清单 | — | `88ae00efdf89ba1a518e28162df89b25b038e7fa1a1a520bca6e789223410f4e` |

签名已验证：`pulse_sign.py verify-manifest` 返回 `{"verified": true}`。目录校验通过：`catalog.py validate --only com.sayagoodbye.pathformats` → `catalog ok: 3 publishers, 12 extensions`。

## 发布前仍要做

1. 把 `SayaGoodBye/pulse-pathformats` 转为公开，或提供可复现的构建说明；审核要求源码可获取。
2. 在该仓库创建 `v1.0.0` Release，上传本目录的 `.pulse-ext` 与 `.sig.json`。
3. 确认 Release 资产地址与 `extension.json` 里的 `package.url`、`signature.url` 完全一致。
4. 需要 1.0.64 及以上宿主；`sdkPreview: 3`。`sdkPreview: 0`（1.0.65 正式 SDK）当前不被目录接收。
5. 确认 `id` 命名。`pulse.*` 保留给官方；`com.sayagoodbye.pathformats` 不在该前缀下，但含 `pulse` 字样，维护者可能要求改为 `io.github.SayaGoodBye.pathformats`。
6. 私钥在 `%LOCALAPPDATA%\PulseSigning\pathformats\publisher.private.blob`，只在本机保存，任何仓库都不提交。

## 提交 PR 时

- 目标仓库：`jimmgreen/pulse-extensions`
- 新增两个文件：
  - `publishers/d6b9e1e6996acc58b842ca22ecb55c25b3f7814e3e157d0c541b86303b835458.json`
  - `extensions/com.sayagoodbye.pathformats/extension.json`
- 提交前本地跑：`python tools/catalog.py validate --download --only com.sayagoodbye.pathformats`（README 写完后 URL 才可下载）
- PR 说明里写：功能、所需资源（`settings.own`）、宿主版本、无网络上传、无文件写入（只写剪贴板）。
