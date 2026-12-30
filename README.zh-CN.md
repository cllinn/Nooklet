<div align="right">
  <a href="README.md">English</a> · <a href="README.zh-CN.md">简体中文</a>
</div>

<div align="center">
  <h1>Nooklet</h1>
  <p><strong>贴在屏幕边缘的 Windows 待办</strong></p>
  <p>写文档、回消息时，扫一眼就知道接下来该做什么。</p>
  <p>
    <a href="https://github.com/cllinn/Nooklet/releases/latest"><strong>下载 Windows 版</strong></a>
    · <a href="docs/guide.md">使用指南</a>
  </p>
  <p>Windows 10 22H2 / Windows 11 · x64 · 解压即用 · 无需账号</p>
</div>

<p align="center">
  <img src="docs/screenshots/dock-demo.gif" alt="鼠标移到右侧把手时展开待办清单，移开后收起。" width="840">
</p>

## 小窗贴边，临期变色

把清单拖到屏幕左、右或上边缘，移开鼠标就收成一个小把手，再移回来就展开。也可以让清单一直置顶。任务临近截止时会标黄或标红，收起时也能从把手的颜色看出紧急程度。

## 开会前会提醒，改期时看月历

**会议开始前 30 分钟**，Nooklet 会发一条 Windows 通知。窗口收进托盘时也能提醒。编辑时点日历选日期，滚动小时和分钟定时间。

点清单上的日历图标，打开大月历。**蓝色是任务截止，绿色是会议开始。** 点某天可以在右侧看当天所有安排，点条目就能改期。

<p align="center">
  <img src="docs/screenshots/calendar.png" alt="Nooklet 月历。蓝色标记任务截止，绿色标记会议开始，右侧显示选中日期的安排。" width="840">
</p>

## 聊天里看到的待办，可以顺手记下来

在聊天、网页或文档里选中文字，按一次快捷键，Nooklet 就能把识别出的待办和截止时间写进清单。也可以从支持 IMAP 的邮箱预览和提取待办。两项功能都用本地推理，模型按需安装。 [划词使用说明](docs/guide.md#从选中的文字新建待办) · [邮件导入与模型安装](docs/mail.md)

也可以让 AI 助手往同一份清单里添加任务、更新进度。装好 Codex Skill 后，直接说「用 Nooklet 帮我记一条待办，下周五下午三点交周报」。 [安装 Codex Skill](docs/guide.md#安装可选的-codex-skill) · [CLI 参考](docs/cli.md)

## 一分钟上手

1. 在发布页下载 Windows x64 压缩包并解压。 [下载最新版](https://github.com/cllinn/Nooklet/releases/latest)
2. 双击 `NookletDesktop.exe`，把小窗拖到你顺手的位置。
3. 点「新建任务或会议」，记下第一件事。

任务、月历和会议提醒开箱可用，无需安装 Python 或模型。清单和设置保存在本机。 [数据、升级与备份](docs/guide.md#数据升级与备份)

如果 Nooklet 帮你少漏了一件事，欢迎在 GitHub 上点个 Star。遇到问题或有建议，也欢迎留言。 [GitHub 仓库](https://github.com/cllinn/Nooklet) · [反馈建议](https://github.com/cllinn/Nooklet/issues)

[开发与构建](CONTRIBUTING.md) · [更新记录](CHANGELOG.md) · [MIT 许可证](LICENSE)
