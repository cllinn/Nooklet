import datetime as dt
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from selection_task import task_from_reply


TODAY = dt.date(2026, 12, 18)
NOTICE = "请务必于12月21日12：00前在在线文档内填写学习心得（200-300字）"


def model_reply(action, deadline="", date="", time=""):
    return {"kind": "task", "action_quote": action, "title": "填写学习心得",
            "deadline_quote": deadline, "date": date, "time": time}


class SelectionTests(unittest.TestCase):
    def test_accepts_formatting_differences_in_model_quote(self):
        reply = model_reply("12 月 21 日 12:00 前在在线文档内填写学习心得",
                            "12 月 21 日 12:00 前", "2026-12-21", "12:00")
        self.assertEqual(task_from_reply(reply, NOTICE, TODAY), ("填写学习心得", "2026-12-21T12:00"))

    def test_normalizes_deadline_quote_with_multiple_dates(self):
        text = "12月20日开始，１２月２１日１２： ００前填写学习心得"
        reply = model_reply(text, "12 月 21 日 12:00 前", "2026-12-20", "10:00")
        self.assertEqual(task_from_reply(reply, text, TODAY), ("填写学习心得", "2026-12-21T12:00"))

    def test_accepts_model_summary_that_is_not_a_verbatim_quote(self):
        summary = "明天下午12点前完成学习心得并提交"
        reply = model_reply(summary, "明天下午12点前", "2026-12-19", "12:00")
        self.assertEqual(task_from_reply(reply, NOTICE, TODAY), ("填写学习心得", "2026-12-19T12:00"))

    def test_keeps_spaces_inside_english_text_and_numbers(self):
        result = task_from_reply(model_reply("re signup code"), "resignup code", TODAY)
        self.assertEqual(result, ("填写学习心得", ""))

    def test_unverified_deadline_is_ignored(self):
        text = "请填写学习心得"
        reply = model_reply(text, "明天 10:00", "2026-12-19", "10:00")
        self.assertEqual(task_from_reply(reply, text, TODAY), ("填写学习心得", ""))


if __name__ == "__main__":
    unittest.main()
