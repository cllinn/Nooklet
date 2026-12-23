# Nooklet CLI 参考

在 Windows x64 上直接使用 `nooklet.exe`。不依赖桌面进程。推荐 PowerShell 7，使用 UTF-8 处理输出。命令行中的时间按本地日历解释，日期和钟点之间可以用 `T` 或空格。

## 一次完整操作

以下示例会创建一条真实任务。在临时目录试用时，可先将当前 PowerShell 进程的 `NOOKLET_HOME` 设为一个单独的绝对目录。

```powershell
$cli = '.\nooklet.exe'
$t = & $cli add '整理周报' --owner ai --due none | ConvertFrom-Json
if ($LASTEXITCODE) { throw '创建失败' }
$t = & $cli update $t.id --state doing --progress '已整理本周数据' --if-revision $t.revision | ConvertFrom-Json
if ($LASTEXITCODE) { throw '进度未保存' }
# 工作实际完成后再执行
& $cli done $t.id --if-revision $t.revision
& $cli list --view archive --search '整理周报'
```

## 命令

| 调用 | 说明 |
| --- | --- |
| `add TITLE [字段]` | 创建，必填单行标题。默认用户、待办、不静音，无需填写进度 |
| `list [--view active\|archive\|all] [--owner user\|ai] [--search TEXT]` | 返回数组。默认活动任务，标题子串匹配，区分大小写 |
| `get ID` | 读取一条，含归档 |
| `update ID [字段] [--if-revision N]` | 只改给出的字段，至少提供一个字段。归档任务需先恢复 |
| `done ID [--if-revision N]` | 记录实际完成时间并归档 |
| `restore ID [--if-revision N]` | 从归档恢复为待办并清空实际完成时间 |
| `settings` | 读取全局提醒设置 |
| `settings [--red on\|off] [--lead N] [--yellow on\|off] [--previous HH:mm]` | 修改给出的全局设置 |
| `mail-seen SHA256` | 查询邮件标识是否已处理 |
| `mail-import SHA256` | 从标准输入读取 UTF-8 任务行，原子提交邮件及任务 |
| `--help` / `--version` | 输出纯文本帮助或版本 |

## 任务字段

| 参数 | 可选值与默认值 |
| --- | --- |
| `--title TEXT` | 仅更新时使用，新增时标题放在 add 后面。上限 4096 个 UTF-8 字节 |
| `--created TIME` | 形如 `2027-01-15T09:00`，新建时默认当前时间 |
| `--type task` / `--type schedule` | 普通任务或日程，新增时默认 task，更新时可切换。旧值 `meeting` 仍可读取和传入 |
| `--due TIME` | 任务截止时间或日程开始时间。新增时省略取操作时刻之后的下一个 17:00。仅普通任务可用 `none` 表示长期 |
| `--end TIME` | 日程结束时间，可选且不得早于开始时间。仅日程可用 |
| `--owner user` / `--owner ai` | 负责人，默认 user |
| `--state todo` / `--state doing` | 活动状态，默认 todo。完成用 done 命令 |
| `--progress TEXT` | 可选进度说明，整体替换，允许多行，最多 16384 个 UTF-8 字节 |
| `--clear-progress` | 清空进度说明，不与 --progress 同用 |
| `--mute on` / `--mute off` | 单条静音，默认 off |

例如，`nooklet add "党建带团建主题活动" --type schedule --due 2027-01-15T13:30 --end 2027-01-15T15:00` 会安排一项日程。桌面程序运行时会在开始前 30 分钟发送 Windows 通知，收进托盘也有效。改期用 `update ID --due TIME`，单场静音用 `--mute on`。全局标红提前量只影响变色。日程开始后 `overdue` 仍为 false。

### 输出与并发

成功输出任务对象、数组或设置对象，失败在标准错误输出 JSON。典型任务如下。

```json
{
  "id": 12,
  "title": "整理周报",
  "type": "task",
  "created": "2027-01-15T09:00",
  "due": null,
  "owner": "ai",
  "state": "doing",
  "progress": "已整理本周数据",
  "muted": false,
  "completed": null,
  "revision": 2,
  "alert": "none",
  "overdue": false
}
```

`alert` 由读取时的时钟与设置计算，可为 `none`、`yellow`、`red`。`completed` 记录实际完成时间，和计划截止时间 `due` 分开。全局设置包括 `red`、`yellow` 两个布尔值、提前分钟 `lead` 和前一日提醒时刻 `previous`。

按 ID 修改，避免用标题作为唯一标识。Agent 应使用最近一次读取的 `revision` 作为 `--if-revision`。发生冲突先重读，确认变更仍然适用后再写。未提供条件时，工具仍会拒绝覆盖同一命令执行过程中发生的外部修改。重复完成已归档任务或恢复活动任务会返回当前记录，指定过时版本时仍会报冲突。创建命令每次都会新增记录，返回不明时先核对。

| 退出码 | 含义 |
| --- | --- |
| 0 | 成功 |
| 1 | 数据库、路径等运行错误 |
| 2 | 参数无效 |
| 3 | 找不到 ID |
| 4 | 版本或任务状态冲突 |

错误示例为 `{"code":3,"error":"找不到任务 #99"}`。桌面端会收到变更通知，系统隔离导致通知无法送达时，每分钟复查数据库版本。

邮件导入每行依次为任务标题、可空的本地截止时间和原文摘录，以制表符分隔。同一个小写 SHA-256 标识只导入一次，空输入会记录已完成检查的无任务邮件。日常收件使用 [邮件同步工具](mail.md)。
