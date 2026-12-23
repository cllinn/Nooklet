"""Black-box tests of the shipped JSON contract, always with a disposable data folder."""
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timedelta
import json
import os
import sqlite3
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


EXE = Path(sys.argv.pop(1)).resolve()


class Commands(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.home = Path(folder.name) / "任务 data"

    def cli(self, *args, code=0, stdin=b""):
        response = subprocess.run(
            [EXE, *map(str, args)], env={**os.environ, "NOOKLET_HOME": str(self.home)},
            input=stdin, capture_output=True, timeout=30, check=False,
        )
        self.assertEqual(response.returncode, code, (args, response.stdout, response.stderr))
        self.assertFalse(response.stdout if code else response.stderr)
        data = json.loads((response.stderr if code else response.stdout).decode("utf-8"))
        if code:
            self.assertEqual(data["code"], code)
        return data

    def test_contract(self):
        title = '整理会议记录 "A" \\ ☕'
        item = self.cli("add", title)
        self.assertEqual(item["title"], title)
        self.assertEqual(item["owner"], "user")
        self.assertEqual(item["state"], "todo")
        self.assertEqual(item["progress"], "")
        self.assertIsNone(item["completed"])
        created = datetime.fromisoformat(item["created"])
        due = created.replace(hour=17, minute=0) + timedelta(days=int(created.hour >= 17))
        self.assertEqual(item["due"], due.isoformat(timespec="minutes"))
        other = self.cli("add", title, "--owner", "ai", "--due", "none")
        task = other["id"]
        self.assertNotEqual(task, item["id"])
        self.assertIsNone(other["due"])
        self.assertEqual(self.cli("list", "--owner", "ai", "--search", "会议"), [other])
        result = self.cli("update", task, "--state", "doing", "--progress", "已整理\n待核对",
                          "--mute", "on", "--if-revision", other["revision"])
        self.assertEqual(result["progress"], "已整理\n待核对")
        self.assertTrue(result["muted"])
        self.cli("done", task, "--if-revision", other["revision"], code=4)
        self.assertEqual(self.cli("get", task), result)
        result = self.cli("update", task, "--clear-progress", "--title", "查证",
                          "--created", "2024-06-01T15:10", "--due", "2024-06-02 01:30")
        self.assertEqual(result["progress"], "")
        self.assertEqual(result["alert"], "none")
        self.assertTrue(result["overdue"])
        self.assertEqual(self.cli("update", task, "--mute", "off")["alert"], "red")
        done = self.cli("done", task)
        self.assertEqual(done["state"], "done")
        self.assertIsNotNone(done["completed"])
        self.assertEqual(self.cli("done", task), done)
        self.assertEqual(self.cli("list", "--view", "archive"), [done])
        self.assertEqual(len(self.cli("list")), 1)
        self.cli("update", task, "--owner", "user", code=4)
        reopened = self.cli("restore", task)
        self.assertEqual(reopened["state"], "todo")
        self.assertIsNone(reopened["completed"])
        self.assertEqual(self.cli("list", "--view", "archive"), [])
        self.assertEqual(self.cli("get", item["id"]), item)

    def test_schedules(self):
        item = self.cli("add", "周会", "--type", "schedule", "--due", "2024-01-05T09:10",
                        "--end", "2024-01-05T10:10")
        task = item["id"]
        self.assertEqual(item["type"], "schedule")
        self.assertEqual(item["end"], "2024-01-05T10:10")
        self.assertFalse(item["overdue"])
        self.assertEqual(item["alert"], "red")
        self.cli("update", task, "--due", "none", code=2)
        self.assertEqual(self.cli("done", task)["type"], "schedule")
        self.assertEqual(self.cli("restore", task)["type"], "schedule")
        self.assertEqual(self.cli("update", task, "--type", "task", "--due", "none")["type"], "task")
        self.cli("update", task, "--type", "schedule", code=2)
        self.cli("add", "a", "--type", "schedule", "--due", "none", code=2)
        self.cli("add", "a", "--type", "schedule", "--due", "2024-01-05T10:00",
                 "--end", "2024-01-05T09:00", code=2)
        self.cli("add", "a", "--end", "2024-01-05T09:00", code=2)
        self.cli("add", "b", "--type", "unknown", code=2)

    def test_upgrade_existing_tasks(self):
        self.home.mkdir()
        db = sqlite3.connect(self.home / "nooklet.sqlite3")
        try:
            db.executescript("""
                CREATE TABLE tasks(id INTEGER PRIMARY KEY, title, created, due, owner, state,
                                   progress, muted, completed, revision);
                INSERT INTO tasks VALUES(1,'老任务','2025-01-05T08:05',NULL,'ai','doing','说明',1,NULL,3);
                CREATE TABLE reminders(id, red, yellow, lead, previous);
                INSERT INTO reminders VALUES(1,1,1,30,990);
                PRAGMA user_version = 3;
            """)
        finally:
            db.close()
        old = self.cli("get", 1)
        self.assertEqual((old["type"], old["title"], old["revision"], old["due"], old["muted"]),
                         ("task", "老任务", 3, None, True))
        changed = self.cli("update", 1, "--type", "meeting", "--due", "2027-01-05T09:30")
        self.assertEqual(changed["progress"], "说明")
        self.assertEqual(self.cli("get", 1)["type"], "schedule")

    def test_settings(self):
        self.assertEqual(self.cli("settings"), dict(red=True, yellow=True, lead=30, previous="16:30"))
        r = self.cli("settings", "--red", "off", "--lead", "15", "--previous", "17:20")
        self.assertEqual(r, dict(red=False, yellow=True, lead=15, previous="17:20"))
        self.cli("settings", "--previous", "25:20", code=2)
        self.cli("settings", "--lead", "1441", code=2)
        self.assertEqual(self.cli("settings"), r)

    def test_validation(self):
        for args in [("add", "  "), ("add", "a", "--owner", "bot"),
                     ("add", "a", "--due", "2026-02-30T01:10"), ("add", "b", "--bad", "x"),
                     ("add", "x", "--mute", "on", "--mute", "off"),
                     ("get", 0), ("done", "1abc"), ("list", "--view", "bad")]:
            self.cli(*args, code=2)
        self.cli("restore", 789, code=3)
        self.assertEqual(self.cli("list"), [])

    def test_concurrent_cli(self):
        with ThreadPoolExecutor(max_workers=4) as pool:
            rows = list(pool.map(lambda i: self.cli("add", f"任务 {i}"), range(8)))
        self.assertEqual(len({row["id"] for row in rows}), 8)
        self.assertEqual(len(self.cli("list")), 8)

    def test_mail_import_is_atomic_and_idempotent(self):
        key = "a" * 64
        first = "整理邮件\t2027-01-15T15:00\t请整理邮件\n".encode("utf-8")
        second = "归档附件清单\t\t请归档附件清单\n".encode("utf-8")
        self.cli("mail-import", key, stdin=first + b"invalid", code=2)
        self.assertEqual(self.cli("mail-seen", key), {"seen": False})
        self.assertEqual(self.cli("list"), [])
        with ThreadPoolExecutor(max_workers=2) as pool:
            results = list(pool.map(
                lambda _: self.cli("mail-import", key, stdin=first + second), range(2)
            ))
        self.assertEqual(sum(result["imported"] for result in results), 1)
        self.assertEqual(sum(result["tasks"] for result in results), 2)
        self.assertEqual(self.cli("mail-seen", key), {"seen": True})
        tasks = self.cli("list")
        self.assertEqual([task["due"] for task in tasks], ["2027-01-15T15:00", None])
        self.assertEqual(tasks[0]["progress"], "请整理邮件")
        empty = "b" * 64
        self.assertEqual(self.cli("mail-import", empty), {"imported": True, "tasks": 0})
        self.assertEqual(self.cli("mail-seen", empty), {"seen": True})


if __name__ == "__main__":
    unittest.main()
