# 邮件收件与任务提取

Nooklet 的可选收件工具支持公司提供的 TLS IMAP 服务，将识别出的任务写进桌面端共用的清单。请向公司 IT 确认 IMAP 主机、端口、登录名和可用的认证方式。当前连接器使用 IMAP 登录，支持公司允许的密码或应用专用密码。仅开放 OAuth 或自有 HTTPS API 的邮箱需要对应的连接器。

## 安装模型

在 PowerShell 7 中运行，需要 Windows x64 和 Python 3.11 或更新版本。模型、模板和推理运行时默认放在项目或解压目录下的 `.cache\mail-inference`。安装脚本校验每份文件的 SHA-256。

```powershell
.\scripts\setup-mail-inference.ps1
```

安装脚本会列出 GPU。收件工具会优先选检测到的独立显卡，例如这台电脑的 `Vulkan1`。也可以在子命令前用 `--device Vulkan1` 显式指定设备，或用 `--cpu` 在 CPU 上推理。推理进程在同步或预览时启动，监听本机回环地址，随命令退出。可通过 `NOOKLET_INFERENCE_DIR` 指定安装目录。 [固定模型文件](https://huggingface.co/unsloth/Qwen3.5-2B-GGUF/blob/f6d5376be1edb4d416d56da11e5397a961aca8ae/Qwen3.5-2B-Q4_K_M.gguf) · [llama.cpp](https://github.com/ggml-org/llama.cpp)

可以先用一封脱敏的 `.eml` 预览提取结果。

```powershell
python .\scripts\mail-inbox.py extract .\sample.eml --address user@company.example
```

## 账户配置与同步

```powershell
python .\scripts\mail-inbox.py configure --address user@company.example --host imap.company.example
python .\scripts\mail-inbox.py test
python .\scripts\mail-inbox.py watch
```

- 端口默认 993，文件夹默认 `INBOX`。可用 `--port`、`--folder` 和 `--username` 指定公司提供的值。
- `test`、`sync` 和 `watch` 在终端提示输入密码。本机配置文件只保存非密钥字段。
- 首次同步从当时的收件箱末尾开始。要连同最近 5 封导入，首次运行时传 `sync --recent 5`。之后 `watch` 每 120 秒查询新增邮件，可用 `--interval` 调整。
- 同步使用只读模式。正文超过 2 MiB 的邮件会跳过。模型分析纯文本或 HTML 转成的文本，任务需有正文中的原文依据。截止时间只从原文里带年份、日期和钟点的明确期限转换，其余留空。
- 导入结果会出现在桌面清单中，原文摘录保存在任务的进度说明。若先试用，可在当前终端设置绝对路径 `NOOKLET_HOME`，让配置和任务写入测试目录。

0.1.3 会迁移现有任务库。桌面程序、命令行和已安装的 Nooklet Skill 应一起更新到新版。
