<div align="right">
  <a href="README.md">English</a> · <a href="README.zh-CN.md">简体中文</a>
</div>

<div align="center">
  <h1>Nooklet</h1>
  <p><strong>A screen-edge to-do list for Windows</strong></p>
  <p>See what’s next at a glance while you write a document or reply to messages.</p>
  <p>
    <a href="https://github.com/cllinn/Nooklet/releases/latest"><strong>Download for Windows</strong></a>
    · <a href="docs/guide.md">User guide</a>
  </p>
  <p>Windows 10 22H2 / Windows 11 · x64 · Runs after extraction · No account required</p>
</div>

<p align="center">
  <img src="docs/screenshots/dock-demo.gif" alt="Hover over the right-edge handle to open the to-do list and move away to collapse it." width="840">
</p>

## Dock the list and see which tasks are due soon

Drag the list to the left, right, or top edge of the screen. Move the pointer away to collapse it into a small handle, then hover over the handle to reopen it. You can also keep the list on top of other windows. Tasks turn yellow or red as their deadlines approach, and the collapsed handle uses the same colors to show urgency.

## Get meeting reminders and reschedule from the calendar

Nooklet sends a Windows notification **30 minutes before a meeting starts**, even when the window is minimized to the system tray. In the editor, use the calendar to pick a date and scroll the hour and minute fields to set the time.

Select the calendar icon in the list to open the monthly view. **Blue marks task deadlines, and green marks meeting start times.** Select a day to see its items on the right, then select an item to reschedule it.

<p align="center">
  <img src="docs/screenshots/calendar.png" alt="Nooklet’s monthly calendar. Blue marks task deadlines, green marks meeting start times, and the right panel shows items for the selected day." width="840">
</p>

## Capture tasks from selected text or email

Select text in a chat, webpage, or document and press the shortcut. Nooklet extracts tasks and their deadlines and adds them to your list. You can also preview and extract tasks from an IMAP mailbox. Both features use local inference, with a model you can install when you need it. [Capture from selected text](docs/guide.md#从选中的文字新建待办) · [Email import and model setup](docs/mail.md)

An AI assistant can add tasks to the same list and update their progress. After installing the Codex Skill, you can say “Use Nooklet to add a task to submit my weekly report next Friday at 3 p.m.” [Install the Codex Skill](docs/guide.md#安装可选的-codex-skill) · [CLI reference](docs/cli.md)

## Get started in a minute

1. Download and extract the Windows x64 ZIP from the releases page. [Download the latest release](https://github.com/cllinn/Nooklet/releases/latest)
2. Double-click `NookletDesktop.exe` and drag the window to a convenient spot.
3. Use the add button to create your first task or meeting.

Tasks, the calendar, and meeting reminders work without Python or a model. Your list and settings are stored on your computer. [Data, upgrades, and backups](docs/guide.md#数据升级与备份)

If Nooklet helps you keep track of what’s next, consider giving it a star on GitHub. You can also report a problem or suggest an improvement. [GitHub repository](https://github.com/cllinn/Nooklet) · [Issues](https://github.com/cllinn/Nooklet/issues)

[Development and builds](CONTRIBUTING.md) · [Changelog](CHANGELOG.md) · [MIT License](LICENSE)
