"""Host tests for the LunaTranslator configuration plumbing.

desktop_core imports `cryptography` at module level for the TLS pairing helpers,
which this environment does not have. Those helpers are irrelevant to provider
selection, so the test installs a minimal stand-in module before importing.
The code under test (profiles, mutual exclusion, validation) is exercised for
real against a temporary data directory.
"""
import sys
import tempfile
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'translation-plugin'))


def _module(name, **attrs):
    mod = types.ModuleType(name)
    for key, value in attrs.items():
        setattr(mod, key, value)
    sys.modules[name] = mod
    return mod


def install_cryptography_stub():
    if 'cryptography' in sys.modules:
        return
    crypto = _module('cryptography')
    x509 = _module('cryptography.x509', Name=object, NameAttribute=object)
    oid = _module('cryptography.x509.oid', NameOID=object)
    hazmat = _module('cryptography.hazmat')
    primitives = _module('cryptography.hazmat.primitives', hashes=object, serialization=object)
    asymmetric = _module('cryptography.hazmat.primitives.asymmetric', ec=object)
    crypto.x509 = x509
    hazmat.primitives = primitives
    x509.oid = oid


install_cryptography_stub()
# Keep the temporary data directory inside the checkout and create it with
# mkdir: a mkdtemp() directory on this platform carries a DACL that refuses
# child directories, and desktop_core.initialize() creates .private/ below DATA.
_TMP_ROOT = Path(__file__).resolve().parent / '_tmp_luna_cfg'
DATA = _TMP_ROOT / 'data'
DATA.mkdir(parents=True, exist_ok=True)
sys.modules.pop('desktop_core', None)
import os  # noqa: E402

os.environ['VITATRANSLATE_DATA'] = str(DATA)
import desktop_core as core  # noqa: E402


def tearDownModule():
    import shutil
    shutil.rmtree(_TMP_ROOT, ignore_errors=True)


class ProviderSelectionTests(unittest.TestCase):
    def setUp(self):
        for name in ('luna-api.json', 'custom-api.json', 'translation.json'):
            path = DATA / '.private' / name
            if path.exists():
                path.unlink()

    def test_default_is_groq_and_unconfigured(self):
        self.assertEqual(core.active_provider(), 'groq')
        self.assertFalse(core.api_configured())

    def test_saving_luna_makes_it_active_and_configured(self):
        core.save_luna_api('http://127.0.0.1:2333', 'llm_gpt')
        self.assertEqual(core.active_provider(), 'luna')
        self.assertTrue(core.api_configured())
        profile = core.luna_profile()
        self.assertEqual(profile['base_url'], 'http://127.0.0.1:2333')
        self.assertEqual(profile['translator'], 'llm_gpt')
        self.assertTrue(profile['active'])

    def test_luna_needs_only_a_base_url(self):
        core.save_luna_api('http://127.0.0.1:2333')
        self.assertTrue(core.api_configured())
        self.assertEqual(core.luna_profile()['translator'], '')

    def test_custom_api_deactivates_luna(self):
        core.save_luna_api('http://127.0.0.1:2333')
        core.save_custom_api('https://example.invalid/v1', 'vision', 'k')
        self.assertFalse(core.luna_profile()['active'])
        self.assertEqual(core.active_provider(), 'custom')
        self.assertTrue(core.api_configured())

    def test_luna_deactivates_custom(self):
        core.save_custom_api('https://example.invalid/v1', 'vision', 'k')
        core.save_luna_api('http://127.0.0.1:2333')
        self.assertFalse(core.custom_profile()['active'])
        self.assertEqual(core.active_provider(), 'luna')

    def test_select_luna_reactivates_a_saved_profile(self):
        core.save_luna_api('http://127.0.0.1:2333', 'baidu')
        core.save_custom_api('https://example.invalid/v1', 'vision', 'k')
        self.assertEqual(core.active_provider(), 'custom')
        core.select_luna()
        self.assertEqual(core.active_provider(), 'luna')
        self.assertEqual(core.luna_profile()['translator'], 'baidu')

    def test_select_luna_without_a_url_raises(self):
        with self.assertRaises(ValueError):
            core.select_luna()

    def test_trailing_stash_is_stripped(self):
        core.save_luna_api('http://127.0.0.1:2333/')
        self.assertEqual(core.luna_profile()['base_url'], 'http://127.0.0.1:2333')

    def test_remote_http_is_rejected(self):
        with self.assertRaises(ValueError):
            core.luna_api_config('http://example.com:2333')

    def test_localhost_http_is_accepted(self):
        for url in ('http://127.0.0.1:2333', 'http://localhost:2333', 'http://[::1]:2333'):
            self.assertEqual(core.luna_api_config(url)['base_url'], url)

    def test_https_is_accepted(self):
        self.assertEqual(core.luna_api_config('https://luna.example:443')['base_url'],
                         'https://luna.example:443')

    def test_query_and_userinfo_are_rejected(self):
        for url in ('http://127.0.0.1:2333/?a=1', 'http://user:pw@127.0.0.1:2333'):
            with self.assertRaises(ValueError):
                core.luna_api_config(url)

    def test_newline_in_translator_is_rejected(self):
        with self.assertRaises(ValueError):
            core.luna_api_config('http://127.0.0.1:2333', 'a\nb')

    def test_timeout_is_clamped(self):
        self.assertEqual(core.luna_api_config('http://127.0.0.1:2333', timeout_seconds=1)['timeout_seconds'], 5)
        self.assertEqual(core.luna_api_config('http://127.0.0.1:2333', timeout_seconds=9999)['timeout_seconds'], 240)
        self.assertEqual(core.luna_api_config('http://127.0.0.1:2333')['timeout_seconds'], 90)


if __name__ == '__main__':
    unittest.main(verbosity=2)
