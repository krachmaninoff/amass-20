"""Fail-closed tests for the publication boundary, without networking."""
from hashlib import sha256
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import release


class Release(unittest.TestCase):
    def setUp(self):
        self.tag = 'v1.1.1'
        self.data = b'test firmware'
        self.digest = sha256(self.data).hexdigest()
        self.plan = dict(tag=self.tag, sha256=self.digest)

    def test_tag_and_preview(self):
        for ref in ('refs/heads/main', 'refs/tags/'+self.tag):
            self.assertEqual(release.plan(self.plan, ref), (self.tag, self.digest))
        for ref in ('refs/heads/feature', 'refs/tags/v1.1', 'refs/tags/v1.1.2', 'refs/pull/42'):
            with self.assertRaises(ValueError): release.plan(self.plan, ref)
        for version in ('v01.1', 'v1.2.3/extra', 'v1.2;exit', 'v1.2\n'):
            with self.assertRaises(ValueError): release.plan(dict(self.plan, tag=version), 'refs/heads/main')
        with self.assertRaises(ValueError): release.plan(dict(self.plan, sha256=''), 'refs/heads/main')

    def test_assets(self):
        head = release.baseline.git(ROOT,'rev-parse','HEAD').decode().strip()
        with TemporaryDirectory() as tmp, patch.dict(os.environ, GITHUB_REF='refs/heads/main', GITHUB_SHA=head), \
                patch.object(release, 'plan', return_value=(self.tag,self.digest)):
            root = Path(tmp)
            dest = root/'out'
            for name in release.MODIFIED:
                path = root/name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b'source')
            with self.assertRaises(ValueError): release.stage(root, self.data+b'!', head, dest)
            with self.assertRaises(ValueError): release.stage(root, self.data, 'other', dest)
            self.assertFalse(dest.exists())
            release.stage(root, self.data, head, dest)
            release.check_assets(dest, self.tag, self.digest)
            with self.assertRaises(FileExistsError): release.stage(root, self.data, head, dest)
            (dest/'extra.fwsc').touch()
            with self.assertRaises(ValueError): release.check_assets(dest, self.tag, self.digest)
            (dest/'extra.fwsc').unlink()
            (dest/'AMASS-20-v1.1.1.fwsc').write_bytes(b'changed')
            with self.assertRaises(ValueError): release.check_assets(dest, self.tag, self.digest)


if __name__ == '__main__':
    unittest.main()
