"""Cache archive identity and poisoning refusal controls."""
import unittest

from development_cache import decode, decode_provider, encode, manifest
from windows_distribution import digest, json_bytes, make_zip, read_zip


class DevelopmentCacheTests(unittest.TestCase):
    def setUp(self):
        self.identity = {"repo_id": 7, "ref": "refs/heads/dev/ci-cache-experiment",
                         "revision": "a" * 40, "run": 11, "attempt": 1,
                         "tool_identity": "b" * 64}
        self.files = {"0/1/2345R": b"result one", "a/b/cdefR": b"result two"}
        self.inner = encode(self.identity, self.files)

    def test_exact_payload(self):
        self.assertEqual(decode(self.inner, self.identity), self.files)
        for key, wrong in (("repo_id", 9), ("ref", "refs/heads/main"),
                           ("revision", "c" * 40), ("run", 12), ("attempt", 2),
                           ("tool_identity", "d" * 64)):
            with self.subTest(key=key), self.assertRaises(ValueError):
                decode(self.inner, self.identity | {key: wrong})

    def test_corruption_and_inventory(self):
        payload = read_zip(self.inner)
        for changed in (payload | {"0/1/2345R": b"poison"},
                        payload | {"0/1/ffffR": b"extra"},
                        payload | {"ccache.conf": b"remote_storage = attacker"},
                        payload | {"../escapeR": b"escape"}):
            with self.assertRaises(ValueError):
                decode(make_zip(changed), self.identity)
        for name in ("ccache.conf", "0/1/123M", "0/1/stats", "../badR"):
            with self.assertRaises(ValueError):
                encode(self.identity, {name: b"bad"})

    def test_provider_digest(self):
        outer = make_zip({"cache.zip": self.inner})
        self.assertEqual(decode_provider(outer, digest(outer), self.identity), self.files)
        for blob, expected in ((outer + b"bad", digest(outer)), (outer, "f" * 64)):
            with self.assertRaises(ValueError):
                decode_provider(blob, expected, self.identity)
        wrong = make_zip({"cache.zip": self.inner, "extra": b"x"})
        with self.assertRaises(ValueError):
            decode_provider(wrong, digest(wrong), self.identity)


if __name__ == "__main__":
    unittest.main()
