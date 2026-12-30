<div align="center">
  <h1>Nooklet</h1>
  <p><strong>贴在屏幕边缘的 Windows 待办 · A screen-edge to-do list for Windows</strong></p>
  <p>写文档、回消息时，扫一眼就知道接下来该做什么。</p>
  <p>See what’s next at a glance while you write a document or reply to messages.</p>
  <p>
    <a href="https://github.com/cllinn/Nooklet/releases/latest"><strong>下载 Windows 版 / Download for Windows</strong></a>
    · <a href="#简体中文">简体中文</a>
    · <a href="#english">English</a>
  </p>
  <p>Windows 10 22H2 / Windows 11 · x64<br>解压即用，无需账号 · Runs after extraction, no account required</p>
</div>

<p align="center">
  <img src="docs/screenshots/dock-demo.gif" alt="鼠标移到右侧把手时展开待办清单，移开后收起。 Hover over the right-edge handle to open the list and move away to collapse it." width="840">
</p>

## 简体中文

### 小窗贴边，临期变色

把清单拖到屏幕左、右或上边缘，移开鼠标就收成一个小把手，再移回来就展开。也可以让清单一直置顶。任务临近截止时会标黄或标红，收起时也能从把手的颜色看出紧急程度。

### 开会前会提醒，改期时看月历

**会议开始前 30 分钟**，Nooklet 会发一条 Windows 通知。窗口收进托盘时也能提醒。编辑时点日历选日期，滚动小时和分钟定时间。

点清单上的日历图标，打开大月历。**蓝色是任务截止，绿色是会议开始。** 点某天可以在右侧看当天所有安排，点条目就能改期。

<p align="center">
  <img src="docs/screenshots/calendar.png" alt="Nooklet 月历。蓝色标记任务截止，绿色标记会议开始，右侧显示选中日期的安排。" width="840">
</p>

### 聊天里看到的待办，可以顺手记下来

在聊天、网页或文档里选中文字，按一次快捷键，Nooklet 就能把识别出的待办和截止时间写进清单。也可以从支持 IMAP 的邮箱预览和提取待办。两项功能都用本地推理，模型按需安装。 [划词使用说明](docs/guide.md#从选中的文字新建待办) · [邮件导入与模型安装](docs/mail.md)

也可以让 AI 助手往同一份清单里添加任务、更新进度。装好 Codex Skill 后，直接说「用 Nooklet 帮我记一条待办，下周五下午三点交周报」。 [安装 Codex Skill](docs/guide.md#安装可选的-codex-skill) · [CLI 参考](docs/cli.md)

### 一分钟上手

1. 在发布页下载 Windows x64 压缩包并解压。 [下载最新版](https://github.com/cllinn/Nooklet/releases/latest)
2. 双击 `NookletDesktop.exe`，把小窗拖到你顺手的位置。
3. 点「新建任务或会议」，记下第一件事。

任务、月历和会议提醒开箱可用，无需安装 Python 或模型。清单和设置保存在本机。 [数据、升级与备份](docs/guide.md#数据升级与备份)

如果 Nooklet 帮你少漏了一件事，欢迎在 GitHub 上点个 Star。遇到问题或有建议，也欢迎留言。 [GitHub 仓库](https://github.com/cllinn/Nooklet) · [反馈建议](https://github.com/cllinn/Nooklet/issues)

[使用指南](docs/guide.md) · [开发与构建](CONTRIBUTING.md) · [更新记录](CHANGELOG.md) · [MIT 许可证](LICENSE)

## English

### Dock the list and see which tasks are due soon

Drag the list to the left, right, or top edge of the screen. Move the pointer away to collapse it into a small handle, then hover over the handle to reopen it. You can also keep the list on top of other windows. Tasks turn yellow or red as their deadlines approach, and the collapsed handle uses the same colors to show urgency.

### Get meeting reminders and reschedule from the calendar

Nooklet sends a Windows notification **30 minutes before a meeting starts**, even when the window is minimized to the system tray. In the editor, use the calendar to pick a date and scroll the hour and minute fields to set the time.

Select the calendar icon in the list to open the monthly view. **Blue marks task deadlines, and green marks meeting start times.** Select a day to see its items on the right, then select an item to reschedule it.

<p align="center">
  <img src="docs/screenshots/calendar.png" alt="Nooklet’s monthly calendar. Blue marks task deadlines, green marks meeting start times, and the right panel shows items for the selected day." width="840">
</p>

### Capture tasks from selected text or email

Select text in a chat, webpage, or document and press the shortcut. Nooklet extracts tasks and their deadlines and adds them to your list. You can also preview and extract tasks from an IMAP mailbox. Both features use local inference, with a model you can install when you need it. [Capture from selected text](docs/guide.md#从选中的文字新建待办) · [Email import and model setup](docs/mail.md)

An AI assistant can add tasks to the same list and update their progress. After installing the Codex Skill, you can say “Use Nooklet to add a task to submit my weekly report next Friday at 3 p.m.” [Install the Codex Skill](docs/guide.md#安装可选的-codex-skill) · [CLI reference](docs/cli.md)

### Get started in a minute

1. Download and extract the Windows x64 ZIP from the releases page. [Download the latest release](https://github.com/cllinn/Nooklet/releases/latest)
2. Double-click `NookletDesktop.exe` and drag the window to a convenient spot.
3. Use the add button to create your first task or meeting.

Tasks, the calendar, and meeting reminders work without Python or a model. Your list and settings are stored on your computer. [Data, upgrades, and backups](docs/guide.md#数据升级与备份)

If Nooklet helps you keep track of what’s next, consider giving it a star on GitHub. You can also report a problem or suggest an improvement. [GitHub repository](https://github.com/cllinn/Nooklet) · [Issues](https://github.com/cllinn/Nooklet/issues)

[User guide](docs/guide.md) · [Development and builds](CONTRIBUTING.md) · [Changelog](CHANGELOG.md) · [MIT License](LICENSE)
