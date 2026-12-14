"""Regression tests for the universal two-finger multi-focus detail viewer."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CONTROLLER = (
    ROOT / "android/app/src/main/java/com/cleverraven/cataclysmdda/GameReaderController.java"
).read_text(encoding="utf-8")
SEGMENTS = (
    ROOT / "android/app/src/main/java/com/cleverraven/cataclysmdda/ReaderDetailSegments.java"
).read_text(encoding="utf-8")
SURFACE = (
    ROOT / "android/app/src/main/java/com/cleverraven/cataclysmdda/ReaderGestureSurface.java"
).read_text(encoding="utf-8")
EN_STRINGS = (
    ROOT / "android/app/src/main/res/values/strings.xml"
).read_text(encoding="utf-8")
VI_STRINGS = (
    ROOT / "android/app/src/main/res/values-vi/strings.xml"
).read_text(encoding="utf-8")


class DetailViewerOverlayTests(unittest.TestCase):
    def test_segments_helper_splits_lines_and_long_paragraphs(self):
        self.assertIn("ReaderSpokenText.clean(rawText)", SEGMENTS)
        self.assertIn("DECORATIVE_LINE", SEGMENTS)
        self.assertIn("SENTENCE_SPLIT", SEGMENTS)
        self.assertIn("static List<String> split(String rawText)", SEGMENTS)

    def test_all_two_finger_detail_paths_open_focusable_viewer(self):
        self.assertIn("openDetailViewer(spokenMessage);", CONTROLLER)
        self.assertIn("openDetailViewer(full.toString());", CONTROLLER)
        self.assertIn("openDetailViewer(details.toString());", CONTROLLER)
        self.assertIn("openDetailViewer(node.detail);", CONTROLLER)
        self.assertIn("openDetailViewer(information);", CONTROLLER)
        self.assertIn("openDetailViewer(report);", CONTROLLER)
        self.assertIn("openDetailViewer(debugReport);", CONTROLLER)
        self.assertIn("openDetailViewer(travelDetailSpeech(travelState()));", CONTROLLER)
        self.assertIn("openDetailViewer(pocketChoiceSpeech());", CONTROLLER)

    def test_two_finger_swipe_down_closes_detail_viewer_everywhere(self):
        self.assertIn("if (detailViewerOpen) { closeDetailViewer(); return; }", CONTROLLER)
        self.assertIn("&& !detailViewerOpen", CONTROLLER)
        self.assertIn('if (detailViewerOpen) { return presentationEpoch + ":detail-viewer"; }', CONTROLLER)
        # TwoFingerBackGesture fires listener.goBack() -> onBackPressed() whenever
        # directWorldGesturesEnabled() and autonomousDriveTravelActive() are false.
        self.assertIn("TwoFingerBackGesture.matches(", SURFACE)
        self.assertIn("listener.goBack();", SURFACE)
        self.assertIn("public void goBack() { onBackPressed(); }", CONTROLLER)

    def test_detail_viewer_renders_focusable_rows_and_isolates_swipes(self):
        self.assertIn("private void renderDetailViewer()", CONTROLLER)
        self.assertIn("if (detailViewerOpen) {\n"
                      "            root.setBackgroundColor(0xff161616);\n"
                      "            renderDetailViewer();", CONTROLLER)
        self.assertIn("detailViewerIndex = Math.floorMod(detailViewerIndex + delta,", CONTROLLER)
        self.assertIn("if (detailViewerIndex == detailViewerRows.size()) { closeDetailViewer(); }", CONTROLLER)
        self.assertIn("R.string.a11yDetailViewerTitle", CONTROLLER)
        self.assertIn("R.string.a11yDetailViewerClose", CONTROLLER)

    def test_en_and_vi_strings_exist(self):
        for name in ("a11yDetailViewerTitle", "a11yDetailViewerClose"):
            self.assertIn(f'name="{name}"', EN_STRINGS)
            self.assertIn(f'name="{name}"', VI_STRINGS)


if __name__ == "__main__":
    unittest.main()
