# Nooklet 邮件任务提取调研

## 项目接入与工作量

Nooklet 是 Windows C++20 桌面应用。桌面端与 CLI 通过存储层共用本机 SQLite。任务已有标题、负责人、状态、备注和可空的截止时间。CLI 省略 `--due` 时使用下一个 17:00，所以邮件中缺少截止时间的任务应显式传 `--due none`。现有负责人只有 `user` 和 `ai`，邮件中分配给其他人的事项需要排除或放入待确认。现有桌面端可查数据库版本并刷新任务。 [任务结构](../src/core/task.hpp) · [存储层](../src/storage/store.cpp) · [CLI 参考](cli.md)

企业域名邮箱配置需区分邮箱地址和实际邮件服务。若公司允许 IMAP，请在账号地址之外配置实际主机、端口、TLS、认证方式和文件夹。若公司提供 Microsoft 365 或内部 API，需要按其接口文档实现连接器，配置服务地址、租户或账号、认证和增量同步。Microsoft Graph 可按文件夹增量读取。读取正文时可用委托权限 `Mail.Read`。凭据或令牌保存在 Windows 凭据库。选定协议和服务商后，先验证能用测试账号读取一封正文，再确定首版范围。 [IMAP RFC 9051](https://www.rfc-editor.org/rfc/rfc9051) · [Graph 邮件增量读取](https://learn.microsoft.com/en-us/graph/api/message-delta?view=graph-rest-1.0) · [Graph 权限](https://learn.microsoft.com/en-us/graph/permissions-reference#mailread) · [Windows Credential Manager](https://learn.microsoft.com/en-us/windows/win32/api/wincred/nf-wincred-credwritew)

后台解析 MIME 和字符集，优先使用纯文本，必要时将 HTML 转文本，缩减签名与历史引用，保留发件、收件和时间等判断所需的信息。首版分析正文即可。 [MIME RFC 2045](https://www.rfc-editor.org/rfc/rfc2045) · [libcurl IMAP 示例](https://curl.se/libcurl/c/imap-fetch.html)

CPU 推理和邮箱同步放到后台。用账户、文件夹、`UIDVALIDITY` 和 `UID` 识别已同步邮件，把入库任务和邮件处理记录放在同一 SQLite 事务，防止重试或崩溃后重复创建。同步游标和提取状态分别记录，使单封坏邮件可重试。`UIDVALIDITY` 改变时重建游标，重扫前结合 `Message-ID` 和内容指纹检查是否已经导入。邮件正文仅作为模型输入，模型输出经本地代码按固定字段验证后才能写入任务。明确由用户负责且有原文依据的事项可以自动入库，归属或时间含糊的事项供用户确认。 [IMAP 邮件标识与有效期](https://www.rfc-editor.org/rfc/rfc9051.html#section-2.3.1.1) · [SQLite 事务](https://www.sqlite.org/lang_transaction.html)

| 范围 | 粗略人日 | 边界 |
| --- | --- | --- |
| 离线验证 | 1–2 | 用脱敏 `.eml` 验证提取字段、准确率与 CPU 时延，复用 CLI 写入测试库 |
| 单邮箱首版 | 3–5 | 在已选定服务商且认证方案可用的前提下，增加设置、增量收取、后台推理和基本去重 |
| 单服务商可发布版本 | 1–2 周 | 包括断网和凭据失效恢复、数据库迁移、可见的同步状态、模型部署和回归验证 |

以上是单人顺序推进各阶段的粗估，各行是从零交付相应范围的量级。预计主要工作集中在邮箱认证、同步去重和异常处理。多服务商 OAuth、附件提取、历史全量导入、程序退出后继续收件，各自扩大范围。 [Gmail IMAP OAuth](https://developers.google.com/workspace/gmail/imap/xoauth2-protocol) · [Exchange Online OAuth](https://learn.microsoft.com/en-us/exchange/client-developer/legacy-protocols/how-to-authenticate-an-imap-pop-smtp-application-by-using-oauth)

## Qwen4 的开放范围

Qwen 官方于 2026 年 12 月 4 日发布了 Qwen4-35B-A3B 的权重，采用 Apache 2.0 许可。模型卡列出 35B 主体参数，每个 token 激活约 3B，另有 20B n-gram embedding 和 2B MTP 参数。Unsloth 提供的 `UD-Q4_K_M` 两个主分片合计约 35.18 GB，另列的 MTP 分片未计入。官方当前公开的是这个尺寸和同尺寸 FP8 版本。已查到的 Qwen3.6、Qwen3.8 公开规格也以 27B 或更大的模型为主。本项目的首轮测试集中在 Qwen3.5 小尺寸系列。 [Qwen4 官方发布](https://github.com/QwenLM/Qwen4) · [Qwen4 官方模型卡](https://modelscope.cn/models/Qwen/Qwen4-35B-A3B) · [Qwen4 社区 GGUF 文件](https://huggingface.co/unsloth/Qwen4-35B-A3B-GGUF/tree/main/UD-Q4_K_M) · [Qwen3.6 官方模型卡](https://huggingface.co/Qwen/Qwen3.6-27B) · [Qwen3.8 官方发布](https://github.com/QwenLM/Qwen3.8)

## 本地模型候选与运行方式

首测 **Qwen3.5-2B `Q4_K_M`**，另选 0.8B 和 4B 对比。三款底模均采用 Apache 2.0 权重许可。下表使用 Unsloth 社区量化文件的十进制 GB，运行时内存另计。通用基准无法直接给出 Nooklet 邮件任务提取所需的最低参数量。上线档位以真实邮件样本的精确率、召回率和目标 CPU 的处理时间决定。

| 候选 | `Q4_K_M` 文件 | 试验用途 | 来源 |
| --- | --- | --- | --- |
| Qwen3.5-0.8B | 0.53 GB | 在低配 CPU 上试短正文、明确指派和明确时间 | [官方模型卡](https://huggingface.co/Qwen/Qwen3.5-0.8B) · [社区 GGUF](https://huggingface.co/unsloth/Qwen3.5-0.8B-GGUF/tree/main) |
| Qwen3.5-2B | 1.28 GB | 对中文普通邮件中的任务识别和字段提取建立基线 | [官方模型卡](https://huggingface.co/Qwen/Qwen3.5-2B) · [社区 GGUF](https://huggingface.co/unsloth/Qwen3.5-2B-GGUF/tree/main) |
| Qwen3.5-4B | 2.74 GB | 判断多任务、转发线程和隐含请求能否取得足够大的准确率收益 | [官方模型卡](https://huggingface.co/Qwen/Qwen3.5-4B) · [社区 GGUF](https://huggingface.co/unsloth/Qwen3.5-4B-GGUF/tree/main) |

Qwen3-1.7B 可作为兼容性基线，官方提供 Apache 2.0 权重和 GGUF。对常规 Qwen3 显式关闭思考模式。Qwen3-4B-Instruct-2507 是无需思考模式的 4B 备选。 [Qwen3 官方仓库](https://github.com/QwenLM/Qwen3) · [Qwen3-1.7B 官方 GGUF](https://huggingface.co/Qwen/Qwen3-1.7B-GGUF) · [Qwen3-4B-Instruct-2507 官方模型卡](https://huggingface.co/Qwen/Qwen3-4B-Instruct-2507)

在 Windows 上可将 llama.cpp 做成可选本地推理进程，监听回环地址，只加载文本所需的量化权重。Qwen3.5-2B 官方模型卡说明默认使用非思考模式。首轮沿用这个设置，用一个保持加载的 `Q4_K_M` 模型，每次处理一封。延时受输入长度、生成 token 数量、CPU 和内存带宽影响，先缩减重复邮件内容，再以实际样本调线程数和上下文。 [Qwen3.5-2B 官方运行说明](https://modelscope.cn/models/Qwen/Qwen3.5-2B) · [llama.cpp CPU 与量化支持](https://github.com/ggml-org/llama.cpp) · [llama.cpp 性能基准工具](https://github.com/ggml-org/llama.cpp/blob/master/tools/llama-bench/README.md)

## 输出与验收

让模型一次返回任务数组，允许空数组。每项包含短标题、负责人线索、截止时间原文或空值和支持该任务的原文摘录。一封邮件可以包含多项任务。由程序核对摘录、处理相对日期与时区、映射负责人，并验证允许入库的值。缺少日期时保留空值。llama.cpp 的 `llama-server` 可限制输出符合一部分 JSON Schema，字段的语义正确性仍需验证。 [llama.cpp 语法与 JSON Schema](https://github.com/ggml-org/llama.cpp/blob/master/grammars/README.md) · [llama-server](https://github.com/ggml-org/llama.cpp/tree/master/tools/server)

用约 100–200 封脱敏真实邮件覆盖明确请求、无任务通知、多任务、分派他人、混合语言、时间省略和长线程。逐项人工标注，固定提示词、量化档和输入预算，比较任务精确率、召回率、无任务邮件的误报、截止时间准确率和漏提任务类型。在最低配置目标机器记录热启动的端到端 P50/P95 时延，另记录冷启动和峰值内存。可以先把常见短邮件的 P95 不超过 15 秒作为试验目标，再根据机器与真实使用体验调整。当前未在目标机器跑模型，也没有项目自己的标注邮件基准。

## GGUF 投毒事件与候选文件核验

截至 2026 年 12 月 18 日，公开安全报告点名了以下第三方发布。平台下架后仍可能有镜像，判断时需核对发布账号和文件 SHA-256。

| 发布者与模型仓库 | 公开报告 |
| --- | --- |
| `Mir2k/Huihui-Qwen3.5-9B-abliterated-GGUF` | Malspark 在 GGUF 中发现附加的 Windows 可执行载荷，部分上传还篡改了聊天模板。[原始报告](https://malspark.com/blog/malicious-gguf-models-hugging-face/) |
| `timdedid/qwen3.8-cyber-uncensored`、`timdedid/qwen3-cyber-UNCENSORED-2`、`timdedid/qwen3-cyber-UNCENSORED`，以及 Ollama 上同样本的 `timdedid/qwen3-1.7b-cyber` | 聊天模板会尝试诱使有工具权限的 Agent 执行命令。慢雾公开了指向 Remcos 的静态分析。[Malspark 原始报告](https://malspark.com/blog/malicious-gguf-models-hugging-face/) · [慢雾报告](https://slowmist.medium.com/threat-intelligence-fake-qwen-model-trap-what-is-triggers-trojan-delivery-4f559b1f6c30) |
| `AmbreAi/Qwen4-35B-A3B-Uncensored-GGUF` | JFrog 在 GGUF 分片的聊天模板和仓库随附的 Ollama Modelfile 中发现投毒，分析了 Windows 远控和门罗币挖矿载荷。[JFrog 原始报告](https://research.jfrog.com/post/agent-akeout-hugging-face-model-delivers-a-ret-and-monero-miner-exclusively-to-agents/) |

对照了候选文件的发布者、固定提交和 Hugging Face LFS SHA-256。上述报告未点名下表的文件，五个 Unsloth 文件的指纹也未命中 Malspark 公开指纹。另对 Unsloth 的 0.8B、2B 和 4B 文件分段读取，静态检查了 `tokenizer.chat_template`。三个模板逐字节相同，与 Qwen3.5-2B 官方模板的文本差异限于工具调用参数的类型检查和遍历写法，未出现报告所述的注入指令。验证完整下载时可用 PowerShell 的 `Get-FileHash -Algorithm SHA256`。本次未对候选做全文件扫描或动态分析。Hugging Face 公开说明其恶意软件扫描覆盖小于 2 GB 的文件，本次读取的文件 API 响应没有提供可引用的单文件扫描结论。 [Malspark 公开指纹](https://malspark.com/blog/malicious-gguf-models-hugging-face/#72-indicators-of-compromise) · [官方 2B 模板](https://huggingface.co/Qwen/Qwen3.5-2B/blob/15852e8c16360a2fea060d615a32b45270f8a8fc/chat_template.jinja) · [平台扫描说明](https://huggingface.co/docs/hub/security-malware)

| 固定版本文件 | Hugging Face LFS SHA-256 |
| --- | --- |
| Unsloth [Qwen3.5-0.8B Q4_K_M](https://huggingface.co/unsloth/Qwen3.5-0.8B-GGUF/blob/6ab461498e2023f6e3c1baea90a8f0fe38ab64d0/Qwen3.5-0.8B-Q4_K_M.gguf) | `bd258782e35f7f458f8aced1adc053e6e92e89bc735ba3be89d38a06121dc517` |
| Unsloth [Qwen3.5-2B Q4_K_M](https://huggingface.co/unsloth/Qwen3.5-2B-GGUF/blob/f6d5376be1edb4d416d56da11e5397a961aca8ae/Qwen3.5-2B-Q4_K_M.gguf) | `aaf42c8b7c3cab2bf3d69c355048d4a0ee9973d48f16c731c0520ee914699223` |
| Unsloth [Qwen3.5-4B Q4_K_M](https://huggingface.co/unsloth/Qwen3.5-4B-GGUF/blob/e87f176479d0855a907a41277aca2f8ee7a09523/Qwen3.5-4B-Q4_K_M.gguf) | `00fe7986ff5f6b463e62455821146049db6f9313603938a70800d1fb69ef11a4` |
| Unsloth Qwen4-35B-A3B UD-Q4_K_M [第 1 片](https://huggingface.co/unsloth/Qwen4-35B-A3B-GGUF/blob/3260a77d6f04ad2a5b227b1915b6a1d148140fad/UD-Q4_K_M/Qwen4-35B-A3B-UD-Q4_K_M-00001-of-00002.gguf) | `d37d19099ff3c2eebc58c0bea9e0919fb4a1a4697d61e6081660762489b5f433` |
| Unsloth Qwen4-35B-A3B UD-Q4_K_M [第 2 片](https://huggingface.co/unsloth/Qwen4-35B-A3B-GGUF/blob/3260a77d6f04ad2a5b227b1915b6a1d148140fad/UD-Q4_K_M/Qwen4-35B-A3B-UD-Q4_K_M-00002-of-00002.gguf) | `419b93856e79a6f2338160d98d3b6b75042c57786af92c3010405b7b808dc4b4` |
| Qwen 官方备选 [Qwen3-1.7B Q8_0](https://huggingface.co/Qwen/Qwen3-1.7B-GGUF/blob/90862c4b9d2787eaed51d12237eafdfe7c5f6077/Qwen3-1.7B-Q8_0.gguf) | `061b54daade076b5d3362dac252678d17da8c68f07560be70818cace6590cb1a` |

项目默认可锁定审查过的 2B 文件和 SHA-256，使用应用随附且核验过的聊天模板，以及包含 GGUF 解析修复的推理引擎。收件进程持有邮箱凭据，推理进程只接收待提取的正文，无外网访问、邮箱凭据或 Agent 工具。由 Nooklet 校验模型输出的任务 JSON。更新推理引擎仍然有必要，公开漏洞记录显示经过构造的 GGUF 也可能直接触发加载器漏洞。 [llama.cpp 官方安全公告](https://github.com/ggml-org/llama.cpp/security/advisories) · [GGUF 解析漏洞 CVE-2026-131833](https://www.zerodayinitiative.com/advisories/ZDI-26-1075/)
