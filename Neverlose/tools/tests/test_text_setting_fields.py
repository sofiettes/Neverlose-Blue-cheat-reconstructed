"""Check the frozen field observations alongside the offline C++ replay."""

import csv
import hashlib
import json
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
CASES = ROOT / "tests" / "text_setting_fields.jsonl"
EVENTS = ROOT / "research-tools" / "text-setting-import" / "reference" / "field-events.tsv"


class TextSettingFields(unittest.TestCase):
    def test_reference_identity(self):
        for path, digest in (
            (CASES, "75fdede610213eb35df189523259b4c1823998b9a6aba92692b828f451be4554"),
            (EVENTS, "2d958256c35de43c131a1df2e8b37c24476188a8f4d5669ace676f9f4fdc12fe"),
        ):
            with self.subTest(file=path.name):
                data = path.read_bytes().replace(b"\r\n", b"\n")
                self.assertEqual(hashlib.sha256(data).hexdigest(), digest)

    def test_events_match_distinct_inputs(self):
        with CASES.open(encoding="utf-8") as source:
            cases = [json.loads(line) for line in source]
        inputs = {json.dumps([case["seed"], case["doc"]], sort_keys=True) for case in cases}
        self.assertEqual(len(cases), 60)
        self.assertEqual(len(inputs), len(cases))
        with EVENTS.open(encoding="utf-8", newline="") as source:
            events = csv.DictReader(source, delimiter="\t")
            for case, event in zip(cases, events, strict=True):
                with self.subTest(case=case["name"]):
                    code, field, _, completed = case["stop"]
                    self.assertEqual(case["name"], event["case"])
                    self.assertEqual(event["stop"], field if code else "return")
                    self.assertEqual(int(event["completed"]), completed)
                    self.assertEqual(int(event["visible_rows"]), len(case["rows"]))
                    for column, key in (("callbacks", "calls"), ("checkpoints", "phases")):
                        order = ",".join(item[0] for item in case[key])
                        self.assertEqual(event[column], order or "-")
