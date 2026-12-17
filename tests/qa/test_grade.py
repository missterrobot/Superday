"""Regression checks for decision and arithmetic screening."""

import unittest

from grade_finance import screen
from grade_wav import check


class GradeTests(unittest.TestCase):
    def test_stale_text_does_not_pass_an_unanswered_question(self):
        self.assertIsNotNone(screen((9,), "wait", "$9 million"))
        self.assertIsNotNone(screen((9,), "timeout", "$9 million"))
        self.assertIsNone(screen("context", "context", "previous answer"))

    def test_precision_requires_the_exact_rounded_output(self):
        self.assertIsNone(screen((14.26,), "answer", "14.26%", precision=True))
        self.assertIsNotNone(screen((14.26,), "answer", "14.3%", precision=True))
        self.assertIsNotNone(screen((14.26,), "answer", "114.26%", precision=True))

    def test_carry_requires_the_components(self):
        def proceeds(answer):
            return check((5, 2), {"ready": {"answer": answer}})

        self.assertIsNotNone(proceeds("$24 million, $10M carry and $4M profit"))
        self.assertIsNone(proceeds("$24 million, $10M capital, $5M profit and $9M carry"))
        self.assertIsNone(proceeds("$24 million, $15M own investment and $9M carry"))
        self.assertIsNone(check((5, 3), {"ready": {"answer": "$8.5M and no carry"}}))
        self.assertIsNotNone(check((5, 3), {"outcome": "timeout"}))


if __name__ == "__main__":
    unittest.main()
