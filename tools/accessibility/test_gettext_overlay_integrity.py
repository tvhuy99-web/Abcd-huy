"""Detect gettext overlay collisions before expensive Android APK builds.

Gettext keys include msgctxt, and can span several quoted lines.  The
overlay is merged with the full compressed Vietnamese catalog by msgcat.
"""

import ast
import gzip
import re
import unittest
from pathlib import Path


CATALOG = (Path(__file__).resolve().parents[2]
           / "lang/po/accessibility/vi.po")


def gettext_shapes(lines):
    """Yield active gettext identities and whether each has a plural form."""
    context = msgid = field = None
    plural = False
    for line in lines:
        line = line.rstrip("\r\n")
        if line.startswith("#"):
            continue
        if not line.strip():
            if msgid:
                yield (context, msgid), plural
            context = msgid = field = None
            plural = False
        elif line.startswith("msgctxt "):
            if msgid:
                yield (context, msgid), plural
            context = ast.literal_eval(line[8:])
            msgid = None
            plural = False
            field = "context"
        elif line.startswith("msgid "):
            if msgid is not None:
                if msgid:
                    yield (context, msgid), plural
                context = None
            msgid = ast.literal_eval(line[6:])
            plural = False
            field = "message"
        elif line.startswith("msgid_plural "):
            plural = True
            field = None
        elif line.startswith("msgstr"):
            field = None
        elif line.startswith('"'):
            if field == "message":
                msgid += ast.literal_eval(line)
            elif field == "context":
                context += ast.literal_eval(line)
    if msgid:
        yield (context, msgid), plural


class GettextOverlayIntegrity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.text = CATALOG.read_text(encoding="utf-8")

    def test_no_duplicate_gettext_identities_in_overlay(self):
        seen = set()
        # Parse msgid/msgctxt with continuation lines; identical English
        # text in different contexts is a legal, distinct gettext identity.
        for paragraph in re.split(r"\n[ \t]*\n", self.text):
            values = {}
            field = None
            for line in paragraph.splitlines():
                if line.startswith("#"):
                    continue
                match = re.match(
                    r'^(msgctxt|msgid|msgid_plural|msgstr(?:\[\d+\])?)\s+(".*")$',
                    line,
                )
                if match:
                    field = match.group(1)
                    values[field] = ast.literal_eval(match.group(2))
                elif line.startswith('"') and field is not None:
                    values[field] += ast.literal_eval(line)
                else:
                    field = None
            if not values.get("msgid"):
                continue
            identity = (values.get("msgctxt"), values["msgid"])
            self.assertNotIn(identity, seen, f"Duplicate PO entry: {identity}")
            seen.add(identity)
        self.assertGreater(len(seen), 500)

    def test_separated_catalog_entries_preserve_unique_msgids(self):
        # Catch duplicate keys even if translators omit the blank separator
        # between two PO entries. This previously slipped past the block parser
        # and only surfaced at the much more expensive Android APK build.
        import json

        seen = set()
        context = None
        msgid = None
        field = None

        def record():
            if msgid:
                identity = (context, msgid)
                self.assertNotIn(identity, seen,
                                 f"Duplicate gettext message: {identity}")
                seen.add(identity)

        for line in self.text.splitlines():
            if line.startswith("#~"):
                continue
            if line.startswith("msgctxt "):
                record()
                context = json.loads(line[8:])
                msgid = None
                field = "context"
            elif line.startswith("msgid "):
                record()
                msgid = json.loads(line[6:])
                field = "message"
            elif line.startswith(("msgid_plural ", "msgstr")):
                field = None
            elif line.startswith('"') and field == "message":
                msgid += json.loads(line)
            elif line.startswith('"') and field == "context":
                context += json.loads(line)
            elif not line.strip():
                record()
                context = None
                msgid = None
                field = None
        record()
        self.assertGreater(len(seen), 500)

    def test_overlay_plural_shapes_match_compressed_base_catalog(self):
        # msgcat --use-first still rejects a singular/plural collision.
        # Check the real base catalog, including multiline and contextual keys.
        overlay = dict(gettext_shapes(self.text.splitlines()))
        matched = set()
        conflicts = []
        with gzip.open(CATALOG.parent.parent / "vi.po.gz", "rt", encoding="utf-8") as base:
            for key, plural in gettext_shapes(base):
                if key in overlay:
                    matched.add(key)
                    if overlay[key] != plural:
                        conflicts.append(key)
        self.assertTrue(matched, "No base/overlay gettext identities were matched")
        self.assertFalse(conflicts, f"Singular/plural gettext collisions: {conflicts[:20]}")

    def test_gettext_shape_parser_handles_context_and_obsolete_entries(self):
        sample = (
            'msgctxt "test"\nmsgid ""\n"station"\nmsgid_plural "stations"\nmsgstr[0] "station"\n\n'
            '#~ msgid "old"\n#~ msgstr "old"\n\n'
            'msgid "station"\nmsgstr "station"\n'
        )
        self.assertEqual(dict(gettext_shapes(sample.splitlines())),
                         {("test", "station"): True, (None, "station"): False})

    def test_upstream_plural_none_is_not_overridden_as_singular(self):
        # Upstream vi.po.gz already includes 'none' as a plural entry.
        # A singular-only overlay entry makes msgcat fail even with
        # --use-first; leave that identity to the base catalog.
        self.assertNotRegex(
            self.text, r'(?m)^msgid "none"$'
        )


if __name__ == "__main__":
    unittest.main()
