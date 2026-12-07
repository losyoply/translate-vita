"""Host tests for the LunaTranslator backend (no Vita, no PC app needed).

A stub LunaTranslator speaks the real wire format, and the assertions check the
result dictionary contract that server.translate_image() already relies on.
"""
import base64
import io
import json
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import luna_backend

PNG = base64.b64decode(
    'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg=='
)


class StubLuna(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    ocr = 'こんにちは'
    translated = '你好'
    ocr_error = None
    translate_error = None
    status = 200
    seen = []

    def log_message(self, *args):
        pass

    def _send(self, code, payload):
        body = json.dumps(payload, ensure_ascii=False).encode('utf-8')
        self.send_response(code)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        path, _, query = self.path.partition('?')
        StubLuna.seen.append(('GET', path, query))
        if StubLuna.status != 200:
            self._send(StubLuna.status, {'error': 'boom'})
            return
        if path == '/api/list/translator':
            self._send(200, [{'id': 'llm_gpt', 'name': '大模型翻译'}, {'id': 'baidu', 'name': '百度'}])
        elif path == '/api/translate':
            if StubLuna.translate_error:
                self._send(200, {'error': StubLuna.translate_error})
            else:
                self._send(200, {'id': 'llm_gpt', 'name': '大模型翻译', 'result': StubLuna.translated})
        else:
            self._send(404, {'error': 'not found'})

    def do_POST(self):
        path = self.path.split('?')[0]
        length = int(self.headers.get('Content-Length') or 0)
        body = json.loads(self.rfile.read(length) or b'{}')
        StubLuna.seen.append(('POST', path, body))
        if StubLuna.status != 200:
            self._send(StubLuna.status, {'error': 'boom'})
            return
        if path == '/api/ocr':
            base64.b64decode(body['image'], validate=True)
            if StubLuna.ocr_error:
                self._send(200, {'error': StubLuna.ocr_error})
            else:
                self._send(200, {'text': StubLuna.ocr, 'results': [{'text': StubLuna.ocr}]})
        else:
            self._send(404, {'error': 'not found'})


def serve(handler, port):
    server = ThreadingHTTPServer(('127.0.0.1', port), handler)
    server.daemon_threads = True
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


class LunaBackendTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.port = 18082
        cls.server = serve(StubLuna, cls.port)
        cls.base = 'http://127.0.0.1:%d' % cls.port

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()

    def setUp(self):
        StubLuna.seen.clear()
        StubLuna.ocr = 'こんにちは'
        StubLuna.translated = '你好'
        StubLuna.ocr_error = None
        StubLuna.translate_error = None
        StubLuna.status = 200

    def cfg(self, **extra):
        cfg = {'provider': 'luna', 'base_url': self.base, 'translator': ''}
        cfg.update(extra)
        return cfg

    def data_url(self):
        return 'data:image/png;base64,' + base64.b64encode(PNG).decode('ascii')

    def test_translates_a_screenshot(self):
        result = luna_backend.translate_image(self.cfg(), self.data_url())
        self.assertEqual(result['translation_status'], 'translated')
        self.assertEqual(result['translation'], '你好')

    def test_calls_ocr_then_translate_in_order(self):
        luna_backend.translate_image(self.cfg(), self.data_url())
        paths = [(method, path) for method, path, _ in StubLuna.seen]
        self.assertIn(('POST', '/api/ocr'), paths)
        self.assertIn(('GET', '/api/translate'), paths)
        self.assertLess(paths.index(('POST', '/api/ocr')), paths.index(('GET', '/api/translate')))

    def test_pinned_translator_is_forwarded(self):
        luna_backend.translate_image(self.cfg(translator='baidu'), self.data_url())
        query = [q for method, path, q in StubLuna.seen if path == '/api/translate'][0]
        self.assertIn('id=baidu', query)

    def test_accepts_bare_base64(self):
        result = luna_backend.translate_image(self.cfg(), base64.b64encode(PNG).decode('ascii'))
        self.assertEqual(result['translation_status'], 'translated')

    def test_empty_ocr_is_empty_not_an_error(self):
        StubLuna.ocr = ''
        result = luna_backend.translate_image(self.cfg(), self.data_url())
        self.assertEqual(result['translation_status'], 'empty')

    def test_ocr_error_is_reported(self):
        StubLuna.ocr_error = 'ocr engine not configured'
        result = luna_backend.translate_image(self.cfg(), self.data_url())
        self.assertEqual(result['translation_status'], 'api_error')
        self.assertEqual(result['error'], 'ocr_error')

    def test_translate_error_is_reported(self):
        StubLuna.translate_error = 'translator not configured'
        result = luna_backend.translate_image(self.cfg(), self.data_url())
        self.assertEqual(result['translation_status'], 'api_error')
        self.assertEqual(result['error'], 'translate_error')

    def test_http_error_keeps_status_code(self):
        StubLuna.status = 500
        result = luna_backend.translate_image(self.cfg(), self.data_url())
        self.assertEqual(result['translation_status'], 'api_error')
        self.assertEqual(result['http_status'], 500)

    def test_unreachable_luna_is_reported(self):
        result = luna_backend.translate_image(
            {'provider': 'luna', 'base_url': 'http://127.0.0.1:18099'}, self.data_url())
        self.assertEqual(result['translation_status'], 'api_error')
        self.assertEqual(result['error'], 'luna_unreachable')

    def test_missing_base_url_is_not_configured(self):
        result = luna_backend.translate_image({'provider': 'luna'}, self.data_url())
        self.assertEqual(result['translation_status'], 'not_configured')

    def test_probe_lists_translators(self):
        ok, names = luna_backend.probe(self.cfg())
        self.assertTrue(ok)
        self.assertEqual([n['id'] for n in names], ['llm_gpt', 'baidu'])

    def test_probe_reports_unreachable(self):
        ok, reason = luna_backend.probe({'base_url': 'http://127.0.0.1:18099'})
        self.assertFalse(ok)
        self.assertEqual(reason, 'unreachable')


    def test_text_only_skips_luna_ocr(self):
        StubLuna.seen.clear()
        result = luna_backend.translate_only(self.cfg(), 'こんにちは')
        self.assertEqual(result['translation_status'], 'translated')
        self.assertEqual(result['translation'], '你好')
        paths = [path for _, path, _ in StubLuna.seen]
        self.assertNotIn('/api/ocr', paths)
        self.assertIn('/api/translate', paths)

    def test_text_only_rejects_blank(self):
        self.assertEqual(luna_backend.translate_only(self.cfg(), '   ')['translation_status'], 'empty')

    def test_text_only_needs_a_base_url(self):
        self.assertEqual(luna_backend.translate_only({'provider': 'luna'}, 'x')['translation_status'],
                         'not_configured')

    def test_text_only_reports_translate_errors(self):
        StubLuna.translate_error = 'translator not configured'
        result = luna_backend.translate_only(self.cfg(), 'こんにちは')
        self.assertEqual(result['translation_status'], 'api_error')
        self.assertEqual(result['error'], 'translate_error')

    def test_text_only_pins_the_translator(self):
        luna_backend.translate_only(self.cfg(translator='baidu'), 'こんにちは')
        query = [q for method, path, q in StubLuna.seen if path == '/api/translate'][0]
        self.assertIn('id=baidu', query)


if __name__ == '__main__':
    unittest.main(verbosity=2)
