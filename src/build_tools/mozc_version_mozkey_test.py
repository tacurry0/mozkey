"""Independent regression tests for Mozkey release-to-MSI version mapping."""

import os
import tempfile
import unittest

from build_tools import mozc_version


class MozkeyReleaseVersionTest(unittest.TestCase):

  def _read_version(self, major, minor, patch):
    values = {
        'MAJOR': '3',
        'MINOR': '33',
        'BUILD': '6153',
        'REVISION': '100',
        'MOZKEY_RELEASE_VERSION_MAJOR': str(major),
        'MOZKEY_RELEASE_VERSION_MINOR': str(minor),
        'MOZKEY_RELEASE_VERSION_PATCH': str(patch),
        'TARGET_PLATFORM': 'Windows',
        'BUILD_OSS': '6153',
        'QT_VERSION': '6.9.1',
        'ENGINE_VERSION': '24',
        'DATA_VERSION': '11',
    }
    with tempfile.TemporaryDirectory() as directory:
      version_file = os.path.join(directory, 'mozc_version.txt')
      with open(version_file, 'w', encoding='utf-8') as file:
        for key, value in values.items():
          file.write('%s=%s\n' % (key, value))
      result = mozc_version.MozcVersion(version_file)
    return result

  def test_mapping_and_independence(self):
    for major, minor, patch, expected in [
        (0, 7, 7, '100.7.7'),
        (0, 7, 8, '100.7.8'),
        (0, 8, 0, '100.8.0'),
        (1, 0, 0, '101.0.0'),
        (155, 255, 65535, '255.255.65535'),
    ]:
      with self.subTest(version=(major, minor, patch)):
        version = self._read_version(major, minor, patch)
        self.assertEqual(
            version.GetMozkeyReleaseVersion(), '%d.%d.%d' % (major, minor, patch))
        self.assertEqual(version.GetMozkeyMsiVersion(), expected)
        self.assertEqual(version.GetVersionString(), '3.33.6153.100')

  def test_rekey_upgrade_from_first_draft(self):
    old_draft = (101, 1, 0)
    versions = []
    for major, minor, patch, expected in [
        (0, 1, 0, '102.1.0'),
        (0, 1, 1, '102.1.1'),
        (0, 5, 0, '102.5.0'),
        (0, 5, 1, '102.5.1'),
        (0, 5, 2, '102.5.2'),
        (0, 5, 3, '102.5.3'),
        (0, 5, 4, '102.5.4'),
        (0, 5, 5, '102.5.5'),
        (0, 5, 6, '102.5.6'),
        (0, 5, 7, '102.5.7'),
        (0, 5, 8, '102.5.8'),
        (0, 5, 9, '102.5.9'),
        (0, 5, 10, '102.5.10'),
        (0, 5, 11, '102.5.11'),
        (0, 5, 12, '102.5.12'),
        (0, 5, 13, '102.5.13'),
        (0, 5, 14, '102.5.14'),
        (0, 5, 15, '102.5.15'),
        (0, 5, 16, '102.5.16'),
        (0, 5, 17, '102.5.17'),
        (0, 5, 18, '102.5.18'),
        (0, 5, 19, '102.5.19'),
        (0, 5, 20, '102.5.20'),
        (0, 5, 21, '102.5.21'),
        (0, 5, 22, '102.5.22'),
        (0, 5, 23, '102.5.23'),
        (0, 5, 24, '102.5.24'),
        (0, 5, 25, '102.5.25'),
        (0, 5, 26, '102.5.26'),
        (0, 5, 31, '102.5.31'),
        (0, 5, 39, '102.5.39'),
        (0, 5, 44, '102.5.44'),
        (0, 5, 50, '102.5.50'),
        (0, 5, 56, '102.5.56'),
        (0, 5, 60, '102.5.60'),
        (0, 5, 65, '102.5.65'),
        (0, 5, 69, '102.5.69'),
        (0, 5, 83, '102.5.83'),
        (0, 5, 91, '102.5.91'),
        (0, 6, 1, '102.6.1'),
        (0, 6, 8, '102.6.8'),
        (0, 6, 12, '102.6.12'),
        (0, 6, 19, '102.6.19'),
        (0, 6, 27, '102.6.27'),
        (0, 6, 40, '102.6.40'),
        (0, 6, 50, '102.6.50'),
        (0, 6, 60, '102.6.60'),
        (0, 6, 78, '102.6.78'),
        (0, 6, 83, '102.6.83'),
        (0, 6, 87, '102.6.87'),
        (0, 6, 91, '102.6.91'),
        (0, 6, 96, '102.6.96'),
        (0, 7, 2, '102.7.2'),
        (0, 7, 6, '102.7.6'),
        (0, 7, 12, '102.7.12'),
        (0, 7, 23, '102.7.23'),
        (0, 7, 34, '102.7.34'),
        (0, 7, 41, '102.7.41'),
        (0, 7, 46, '102.7.46'),
        (0, 7, 52, '102.7.52'),
        (0, 7, 57, '102.7.57'),
        (0, 7, 64, '102.7.64'),
        (0, 7, 69, '102.7.69'),
        (0, 7, 73, '102.7.73'),
        (0, 7, 77, '102.7.77'),
        (0, 7, 84, '102.7.84'),
        (0, 7, 90, '102.7.90'),
        (0, 7, 96, '102.7.96'),
        (0, 8, 0, '102.8.0'),
        (0, 8, 5, '102.8.5'),
        (0, 8, 13, '102.8.13'),
        (0, 8, 20, '102.8.20'),
        (0, 8, 24, '102.8.24'),
        (0, 8, 28, '102.8.28'),
        (0, 8, 40, '102.8.40'),
        (0, 8, 50, '102.8.50'),
        (0, 8, 57, '102.8.57'),
        (0, 8, 76, '102.8.76'),
        (0, 8, 83, '102.8.83'),
        (0, 8, 91, '102.8.91'),
        (0, 8, 99, '102.8.99'),
        (0, 9, 1, '102.9.1'),
        (0, 9, 10, '102.9.10'),
        (0, 9, 17, '102.9.17'),
        (0, 9, 23, '102.9.23'),
        (0, 9, 36, '102.9.36'),
        (0, 9, 43, '102.9.43'),
        (0, 9, 49, '102.9.49'),
        (0, 9, 87, '102.9.87'),
        (0, 9, 88, '102.9.88'),
        (0, 9, 89, '102.9.89'),
        (0, 9, 90, '102.9.90'),
        (0, 9, 91, '102.9.91'),
        (0, 9, 92, '102.9.92'),
        (0, 9, 93, '102.9.93'),
        (0, 9, 95, '102.9.95'),
        (0, 9, 96, '102.9.96'),
        (0, 10, 0, '102.10.0'),
        (0, 10, 1, '102.10.1'),
        (0, 10, 2, '102.10.2'),
        (0, 10, 3, '102.10.3'),
        (0, 10, 4, '102.10.4'),
        (0, 10, 5, '102.10.5'),
        (0, 10, 6, '102.10.6'),
        (0, 10, 7, '102.10.7'),
        (0, 10, 8, '102.10.8'),
        (0, 10, 9, '102.10.9'),
        (0, 10, 10, '102.10.10'),
        (0, 10, 11, '102.10.11'),
        (0, 10, 12, '102.10.12'),
        (0, 10, 13, '102.10.13'),
        (0, 10, 14, '102.10.14'),
        (0, 10, 15, '102.10.15'),
        (0, 10, 16, '102.10.16'),
        (0, 10, 17, '102.10.17'),
        (0, 10, 18, '102.10.18'),
        (0, 10, 19, '102.10.19'),
        (0, 10, 20, '102.10.20'),
        (0, 10, 21, '102.10.21'),
        (0, 10, 22, '102.10.22'),
        (0, 10, 23, '102.10.23'),
        (0, 10, 24, '102.10.24'),
        (0, 10, 25, '102.10.25'),
        (0, 10, 26, '102.10.26'),
        (0, 10, 27, '102.10.27'),
        (0, 10, 28, '102.10.28'),
        (0, 10, 29, '102.10.29'),
        (1, 0, 0, '103.0.0'),
        (153, 255, 65535, '255.255.65535'),
    ]:
      with self.subTest(version=(major, minor, patch)):
        version = self._read_version(major, minor, patch)
        actual = version.GetRekeyMsiVersion()
        self.assertEqual(actual, expected)
        self.assertEqual(version.GetMozkeyReleaseVersion(),
                         '%d.%d.%d' % (major, minor, patch))
        versions.append(tuple(map(int, actual.split('.'))))
    self.assertTrue(all(a < b for a, b in zip(
        [old_draft] + versions, versions)))
    with self.assertRaises(ValueError):
      self._read_version(154, 0, 0).GetRekeyMsiVersion()

  def test_out_of_range_and_invalid(self):
    for major, minor, patch in [
        (156, 0, 0),
        (0, 256, 0),
        (0, 0, 65536),
        (-1, 0, 0),
        ('01', 0, 0),
        ('x', 0, 0),
    ]:
      with self.subTest(version=(major, minor, patch)):
        version = self._read_version(major, minor, patch)
        with self.assertRaises(ValueError):
          version.GetMozkeyMsiVersion()


if __name__ == '__main__':
  unittest.main()
