"""Nooklet inbox setup and read-only preview."""

from email.message import EmailMessage
import queue
from threading import Thread
import tkinter as tk
from tkinter import ttk


class InboxWindow:
    def __init__(self, root, args, mail):
        self.root, self.args, self.mail = root, args, mail
        self.results = queue.Queue()
        self.busy = False
        self.list_config = None
        self.validity = None
        self.status = tk.StringVar(value="填写公司邮箱和 IMAP 服务器，或先试用示例邮件。")

        root.title("Nooklet · 邮箱收件")
        root.geometry("910x680")
        root.minsize(740, 560)
        root.option_add("*Font", ("Microsoft YaHei UI", 10))
        root.protocol("WM_DELETE_WINDOW", self.close)
        frame = ttk.Frame(root, padding=18)
        frame.pack(fill="both", expand=True)
        frame.columnconfigure(0, weight=1)
        frame.rowconfigure(4, weight=2)
        frame.rowconfigure(5, weight=3)
        ttk.Label(frame, text="邮箱收件", font=("Microsoft YaHei UI", 19, "bold")).grid(sticky="w")

        config = ttk.LabelFrame(frame, text="IMAP 连接", padding=10)
        config.grid(row=1, column=0, sticky="ew", pady=(12, 8))
        config.columnconfigure(1, weight=1)
        config.columnconfigure(3, weight=1)
        self.fields = {}
        for index, (key, label, initial) in enumerate((
            ("address", "邮箱地址", ""), ("host", "IMAP 服务器", ""),
            ("username", "登录名（可留空）", ""), ("port", "TLS 端口", "993"),
            ("password", "密码或应用专用密码", ""), ("folder", "文件夹", "INBOX"),
        )):
            row, side = divmod(index, 2)
            column = 2 * side
            ttk.Label(config, text=label).grid(row=row, column=column, sticky="w", padx=(0 if not side else 16, 8))
            value = tk.StringVar(value=initial)
            self.fields[key] = value
            entry = ttk.Entry(config, textvariable=value, show="●" if key == "password" else "")
            entry.grid(row=row, column=column + 1, sticky="ew", pady=4)
            if key == "address":
                entry.focus_set()

        actions = ttk.Frame(frame)
        actions.grid(row=2, column=0, sticky="ew", pady=(0, 6))
        self.controls = []
        for label, handler in (
            ("保存配置", self.save), ("连接并读取邮件头", self.load_headers),
            ("预览选中邮件", self.preview_selected), ("试用示例邮件", self.preview_example),
        ):
            button = ttk.Button(actions, text=label, command=handler)
            button.pack(side="left", padx=(0, 8))
            self.controls.append(button)
        ttk.Label(frame, text="预览只读邮箱，保留未读状态，不导入任务。").grid(row=3, column=0, sticky="w")

        listing = ttk.Frame(frame)
        listing.grid(row=4, column=0, sticky="nsew", pady=8)
        listing.columnconfigure(0, weight=1)
        listing.rowconfigure(0, weight=1)
        self.tree = ttk.Treeview(listing, columns=("subject", "sender", "date"), show="headings", selectmode="browse")
        for key, title, width in (("subject", "主题", 370), ("sender", "发件人", 225), ("date", "日期", 180)):
            self.tree.heading(key, text=title)
            self.tree.column(key, width=width, minwidth=90)
        scroll = ttk.Scrollbar(listing, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=scroll.set)
        self.tree.grid(row=0, column=0, sticky="nsew")
        scroll.grid(row=0, column=1, sticky="ns")
        self.tree.bind("<Double-1>", lambda _: self.preview_selected())
        self.tree.bind("<<TreeviewSelect>>", lambda _: self.update_buttons())

        preview = ttk.Frame(frame)
        preview.grid(row=5, column=0, sticky="nsew")
        preview.columnconfigure((0, 1), weight=1, uniform="preview")
        preview.rowconfigure(0, weight=1)
        self.body = self.preview_pane(preview, 0, "模型读取的正文")
        self.tasks = self.preview_pane(preview, 1, "提取到的任务")
        ttk.Label(frame, textvariable=self.status, wraplength=690).grid(row=6, column=0, sticky="w", pady=(9, 0))

        try:
            saved = mail.read_json(mail.home() / "mail-config.json")
            for key in self.fields.keys() - {"password"}:
                if key in saved:
                    self.fields[key].set(saved[key])
        except FileNotFoundError:
            pass
        except (OSError, ValueError):
            self.status.set("无法读取已保存的邮箱配置，请重新填写。")
        self.update_buttons()

    def preview_pane(self, parent, column, label):
        pane = ttk.LabelFrame(parent, text=label, padding=6)
        pane.grid(row=0, column=column, sticky="nsew", padx=(0, 5) if column == 0 else (5, 0))
        pane.columnconfigure(0, weight=1)
        pane.rowconfigure(0, weight=1)
        text = tk.Text(pane, height=5, width=14, wrap="word", relief="flat", state="disabled",
                       padx=5, pady=5, font=("Microsoft YaHei UI", 10))
        scroll = ttk.Scrollbar(pane, orient="vertical", command=text.yview)
        text.configure(yscrollcommand=scroll.set)
        text.grid(row=0, column=0, sticky="nsew")
        scroll.grid(row=0, column=1, sticky="ns")
        return text

    def set_text(self, widget, value):
        widget.configure(state="normal")
        widget.delete("1.0", "end")
        widget.insert("1.0", value)
        widget.configure(state="disabled")

    def config(self):
        return self.mail.mail_config(**{key: value.get() for key, value in self.fields.items() if key != "password"})

    def connection(self):
        config = self.config()
        password = self.fields["password"].get()
        if not password:
            raise ValueError("请输入公司批准的 IMAP 密码或应用专用密码")
        return config, password

    def save(self):
        try:
            self.mail.save_mail_config(self.config())
        except (OSError, ValueError) as error:
            self.status.set(str(error))
        else:
            self.status.set("邮箱配置已保存。密码仅在当前窗口使用。")

    def update_buttons(self):
        for control in self.controls:
            control.configure(state="disabled" if self.busy else "normal")
        if not self.tree.selection():
            self.controls[2].configure(state="disabled")

    def work(self, status, operation, ready):
        self.busy = True
        self.status.set(status)
        self.update_buttons()

        def run():
            try:
                self.results.put((True, operation()))
            except Exception as error:
                self.results.put((False, str(error)))

        Thread(target=run).start()
        self.root.after(60, self.poll, ready)

    def poll(self, ready):
        try:
            success, value = self.results.get_nowait()
        except queue.Empty:
            self.root.after(60, self.poll, ready)
            return
        self.busy = False
        self.update_buttons()
        if success:
            ready(value)
        else:
            self.status.set(f"操作失败 · {value}")

    def load_headers(self):
        try:
            config, password = self.connection()
        except ValueError as error:
            self.status.set(str(error))
            return
        self.tree.delete(*self.tree.get_children())
        self.list_config = None
        self.set_text(self.body, "")
        self.set_text(self.tasks, "")

        def ready(result):
            self.list_config = config
            self.validity, rows = result
            for uid, subject, sender, date in rows:
                self.tree.insert("", "end", iid=str(uid), values=(subject or "（无主题）", sender, date))
            self.status.set(f"连接成功，已读取 {len(rows)} 封邮件的邮件头。选中一封可预览正文与任务。")

        self.work("正在连接，只读取最近 10 封邮件的邮件头…",
                  lambda: self.mail.recent_headers(config, password), ready)

    def preview_selected(self):
        selected = self.tree.selection()
        if self.busy or not selected:
            return
        try:
            config, password = self.connection()
            if config != self.list_config:
                raise ValueError("连接配置已更改，请先重新读取邮件头")
        except ValueError as error:
            self.status.set(str(error))
            return
        uid = int(selected[0])
        self.set_text(self.body, "")
        self.set_text(self.tasks, "")
        self.work("正在读取所选邮件的正文…",
                  lambda: self.mail.preview_message(config, password, self.validity, uid),
                  lambda raw: self.analyze(raw, config["address"]))

    def preview_example(self):
        message = EmailMessage()
        message["Subject"] = "周报与季度报表"
        message["From"] = "同事 <colleague@example.com>"
        message["To"] = "me@example.com"
        message.set_content("请你整理周报，然后发给我。\n请在 2027-01-15 15:00 前提交季度报表。\n王明负责会议纪要。")
        self.analyze(message.as_bytes(), "me@example.com")

    def analyze(self, raw, account):
        _, body = self.mail.mail_parts(raw)
        self.set_text(self.body, body or "这封邮件没有可提取的正文。")
        self.set_text(self.tasks, "")
        if not body:
            self.status.set("预览完成，未找到可分析的正文。")
            return

        def operation():
            with self.mail.LocalModel(self.args) as model:
                return model.extract(raw, account)

        def ready(tasks):
            summary = "\n\n".join(
                f"{task['title']}\n截止：{task['due'] or '未明确'}\n原文：{task['evidence']}"
                for task in tasks
            )
            self.set_text(self.tasks, summary or "未识别出交给你的任务。")
            self.status.set(f"预览完成，识别到 {len(tasks)} 项任务，未写入任务清单。")

        self.work("正文已读取，正在本机提取任务。首次需要加载模型…", operation, ready)

    def close(self):
        if self.busy:
            self.status.set("当前操作还在进行，请等它结束后再关闭。")
        else:
            self.root.destroy()


def run(args, mail):
    try:
        root = tk.Tk()
    except tk.TclError as error:
        raise RuntimeError("无法初始化 Tkinter") from error
    InboxWindow(root, args, mail)
    root.mainloop()
