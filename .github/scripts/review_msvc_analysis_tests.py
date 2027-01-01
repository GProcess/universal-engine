import unittest

from review_msvc_analysis import JSON_WARNING, SDK_ENABLED_WARNING, SDK_WARNING, classify


class WindowsReviewTests(unittest.TestCase):
    def test_exact_external(self):
        result = classify([SDK_WARNING])
        self.assertEqual(len(result["reviewed_external"]), 1)
        self.assertFalse(result["unexpected"])

    def test_two_independent_vendor_diagnostics(self):
        result = classify([SDK_WARNING, SDK_ENABLED_WARNING])
        self.assertEqual(len(result["reviewed_external"]), 2)
        self.assertFalse(result["unexpected"])

    def test_second_excess_occurrence(self):
        self.assertTrue(classify([SDK_ENABLED_WARNING, SDK_ENABLED_WARNING])["unexpected"])

    def test_excess_occurrence(self):
        self.assertEqual(len(classify([SDK_WARNING, SDK_WARNING])["unexpected"]), 1)

    def test_changed_sdk(self):
        self.assertTrue(classify([SDK_WARNING.replace("26100", "26200")])["unexpected"])

    def test_changed_trace(self):
        self.assertTrue(classify([SDK_WARNING.replace("994, 968", "995, 968")])["unexpected"])

    def test_project_diagnostic(self):
        self.assertTrue(classify([r"D:\source\test.cpp(968) : warning C6101: defect"])["unexpected"])

    def test_driver_warning(self):
        self.assertTrue(classify(["cl : Command line warning D9002 : ignoring unknown option"])["unexpected"])

    def test_stack_warning(self):
        self.assertTrue(classify(["test.cpp(89) : warning C6262: large stack"])["unexpected"])

    def test_exact_pinned_json_occurrences(self):
        result = classify([SDK_WARNING, SDK_ENABLED_WARNING, JSON_WARNING, JSON_WARNING])
        self.assertEqual(len(result["reviewed_external"]), 4)
        self.assertFalse(result["unexpected"])

    def test_excess_json_occurrence(self):
        result = classify([JSON_WARNING] * 3)
        self.assertEqual(len(result["reviewed_external"]), 2)
        self.assertEqual(len(result["unexpected"]), 1)

    def test_changed_json_location(self):
        self.assertTrue(classify([JSON_WARNING.replace("12612", "12613")])["unexpected"])

    def test_changed_json_message(self):
        self.assertTrue(classify([JSON_WARNING.replace("Loop body", "Body")])["unexpected"])

    def test_other_json_path(self):
        self.assertTrue(classify([JSON_WARNING.replace(r"build\assurance-windows\host-json",
                                                       r"app\host")])["unexpected"])

    def test_other_json_warning(self):
        self.assertTrue(classify([JSON_WARNING.replace("C6294", "C4702")])["unexpected"])

    def test_independent_development_json_budget(self):
        development = JSON_WARNING.replace("host-json", "development-json")
        for first, second in ((JSON_WARNING, development), (development, JSON_WARNING)):
            result = classify([first, second, first, second])
            self.assertEqual(len(result["reviewed_external"]), 4)
            self.assertFalse(result["unexpected"])
            self.assertEqual(classify([first] * 3)["unexpected"], [first])

    def test_development_json_requires_exact_identity(self):
        development = JSON_WARNING.replace("host-json", "development-json")
        for old, new in (("development-json", "other"), ("12612", "12613"),
                         ("C6294", "C4702"), ("Loop body", "Body")):
            changed = development.replace(old, new)
            self.assertEqual(classify([changed])["unexpected"], [changed])

    def test_allocation_annotations_must_match(self):
        warning = r"benchmarks\AllocationTracking.cpp(87) : warning C28251: Inconsistent annotation"
        self.assertEqual(classify([warning])["unexpected"], [warning])

    def test_no_diagnostics(self):
        self.assertFalse(classify(["Successful build"])["unexpected"])


if __name__ == "__main__":
    unittest.main()
