# 邮件收件与任务提取

Nooklet 的可选收件工具支持公司提供的 TLS IMAP 服务，将识别出的任务写进桌面端共用的清单。请向公司 IT 确认 IMAP 主机、端口、登录名和可用的认证方式。当前连接器使用 IMAP 登录，支持公司允许的密码或应用专用密码。仅开放 OAuth 或自有 HTTPS API 的邮箱需要对应的连接器。

## 在桌面测试收件

在 Nooklet 打开「设置 → 邮箱收件」。从源码目录也可以运行 `python .\scripts\mail-inbox.py gui`。桌面窗口需要带 Tkinter 的 Python。

1. 点「试用示例邮件」可以直接测试本机 GPU，右侧会显示识别出的任务。
2. 填邮箱地址、公司 IMAP 服务器和应用专用密码。默认端口为 993，文件夹为 `INBOX`。如果登录名与邮箱地址不同，填写公司提供的登录名。
3. 点「连接并读取邮件头」。只加载所选文件夹最近 10 封邮件的主题、发件人和日期。
4. 选中一封并点「预览选中邮件」或双击邮件。窗口显示实际送入模型的正文，以及任务、截止时间和原文依据。预览不会把邮件标为已读，也不会写入任务库或更新同步游标。

「保存配置」持久化连接字段。密码只在当前窗口中使用，关闭窗口后需重新输入。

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

## 自动同步的读取范围

```powershell
python .\scripts\mail-inbox.py configure --address user@company.example --host imap.company.example
python .\scripts\mail-inbox.py test
python .\scripts\mail-inbox.py watch
```

- 端口默认 993，文件夹默认 `INBOX`。可用 `--port`、`--folder` 和 `--username` 指定公司提供的值。
- `test`、`sync` 和 `watch` 在终端提示输入密码。本机配置文件只保存非密钥字段。
- 首次自动同步默认记录当前收件箱的位置，只处理此后进来的邮件，包括已经被其他客户端打开的新邮件。要回溯最近 5 封，首次运行时传 `sync --recent 5`。之后 `watch` 每 120 秒按 IMAP UID 查询新增邮件，可用 `--interval` 调整。
- 自动同步直接只读获取新邮件内容，标题不用于预筛。获取的是有大小上限的原始 MIME 邮件，超过 2 MiB 会跳过。解析后只将标题等少量邮件头、最多 2,400 字符的清理后正文送给模型。正文优先用纯文本，必要时由 HTML 转换。附件不参与分析。
- 任务需要正文中的原文依据。截止时间只从原文里带年份、日期和钟点的明确期限转换，其余留空。
- 导入结果会出现在桌面清单中，原文摘录保存在任务的进度说明。若先试用，可在当前终端设置绝对路径 `NOOKLET_HOME`，让配置和任务写入测试目录。

0.1.3 会迁移现有任务库。桌面程序、命令行和已安装的 Nooklet Skill 应一起更新到新版。
