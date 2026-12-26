"""Checks tools/sign_update.py. The signatures are the samples of RFC 8032, section 7.1."""

import pathlib
import sys
import tempfile
import unittest
from unittest import mock

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.dont_write_bytecode = True

import sign_update  # noqa: E402

SAMPLES = [
    ("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
     "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
     "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46b"
     "d25bf5f0595bbe24655141438e7a100b"),
    ("c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7",
     "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
     "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc659"
     "4a7c15e9716ed28dc027beceea1ec40a"),
]
PASSPHRASE = "correct horse battery"


class SignUpdateTest(unittest.TestCase):
    def setUp(self):
        holder = tempfile.TemporaryDirectory()
        self.addCleanup(holder.cleanup)
        self.folder = pathlib.Path(holder.name)

    def make_release(self):
        (self.folder / "Mulciber-1.2.3-windows-x64.exe").write_bytes(b"installer")
        (self.folder / "Mulciber-1.2.3-windows-x64.zip").write_bytes(b"portable")
        notes = self.folder / "notes.md"
        notes.write_text("Größer, better", encoding="utf-8")
        sign_update.describe(self.folder, notes)

    def test_signs_like_the_standard(self):
        for seed, public, message, expected in SAMPLES:
            seed = bytes.fromhex(seed)
            self.assertEqual(sign_update.public_key(seed).hex(), public)
            self.assertEqual(sign_update.signature(seed, bytes.fromhex(message)).hex(), expected)

    def test_a_key_opens_only_with_its_passphrase(self):
        path = self.folder / "key"
        seed = bytes(range(32))
        sign_update.write_key(path, seed, PASSPHRASE)
        self.assertNotIn(seed.hex(), path.read_text())
        self.assertEqual(sign_update.read_key(path, PASSPHRASE), seed)
        with self.assertRaises(SystemExit):
            sign_update.read_key(path, PASSPHRASE + "s")
        with self.assertRaises(FileExistsError):
            sign_update.write_key(path, seed, PASSPHRASE)

    def test_signs_only_what_is_described(self):
        self.make_release()
        key = self.folder / "key"
        sign_update.write_key(key, bytes(range(32)), PASSPHRASE)
        mark = self.folder / "update.json.sig"
        with mock.patch("getpass.getpass", return_value=PASSPHRASE), mock.patch("builtins.print"):
            sign_update.sign(self.folder, key)
            self.assertEqual(len(mark.read_bytes()), 64)
            mark.unlink()
            (self.folder / "Mulciber-1.2.3-windows-x64.exe").write_bytes(b"Installer")
            with self.assertRaises(SystemExit):
                sign_update.sign(self.folder, key)
        self.assertFalse(mark.exists())

    def test_describes_only_a_complete_release(self):
        self.make_release()
        (self.folder / "Mulciber-1.2.3-windows-x64.zip").unlink()
        with self.assertRaises(SystemExit):
            sign_update.describe(self.folder, self.folder / "notes.md")


if __name__ == "__main__":
    unittest.main()
