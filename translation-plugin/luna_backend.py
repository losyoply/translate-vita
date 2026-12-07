"""LunaTranslator backend for the image-translation path.

LunaTranslator exposes a local HTTP service (Settings -> Network service, default
port 2333):

    POST /api/ocr           {"image": "<base64>"}          -> {"text": ..., "results": [...]}
    GET  /api/translate     ?text=...&id=<translator>      -> {"id":..., "name":..., "result":...}
    GET  /api/list/translator                              -> [{"id":..., "name":...}, ...]

This module turns one screenshot request into the same result dictionary that
server.upstream() returns, so the rest of the project (region_text(), the
subtitle renderer, the status endpoint) needs no knowledge of Luna at all.

Only the standard library is used, so the module also runs outside the packaged
desktop app.
"""
import base64
import binascii
import json
from urllib.error import HTTPError, URLError
from urllib.parse import urlencode
from urllib.request import ProxyHandler, Request, build_opener

OPENER = build_opener(ProxyHandler({}))     # never send a localhost call via a proxy
DEFAULT_TIMEOUT = 90.0


class LunaError(Exception):
    """Luna answered with an error, or could not be reached."""

    def __init__(self, message, http_status=None):
        super().__init__(message)
        self.http_status = http_status


def _call(base, path, params=None, body=None, timeout=DEFAULT_TIMEOUT):
    url = base.rstrip('/') + path
    if params:
        url += '?' + urlencode(params)
    data = None
    headers = {'Accept': 'application/json'}
    if body is not None:
        data = json.dumps(body).encode('utf-8')
        headers['Content-Type'] = 'application/json'
    request = Request(url, data=data, headers=headers, method='POST' if data else 'GET')
    try:
        with OPENER.open(request, timeout=timeout) as response:
            raw = response.read()
    except HTTPError as exc:
        raise LunaError('http_%d' % exc.code, http_status=exc.code) from exc
    except URLError as exc:
        raise LunaError('unreachable') from exc
    except OSError as exc:
        raise LunaError('unreachable') from exc
    if not raw.strip():
        return {}
    try:
        return json.loads(raw.decode('utf-8', 'replace'))
    except ValueError as exc:
        raise LunaError('invalid_json') from exc


def ocr_text(payload):
    """Luna's OCRResult serialises as {text, results?}; accept either shape."""
    if isinstance(payload, str):
        return payload.strip()
    if isinstance(payload, list):
        return '\n'.join(filter(None, (ocr_text(item) for item in payload))).strip()
    if not isinstance(payload, dict):
        return ''
    if payload.get('error'):
        raise LunaError('ocr_error')
    text = payload.get('text')
    if isinstance(text, str) and text.strip():
        return text.strip()
    results = payload.get('results')
    if isinstance(results, list):
        parts = []
        for item in results:
            value = item.get('text') if isinstance(item, dict) else item
            if isinstance(value, str) and value.strip():
                parts.append(value.strip())
        return '\n'.join(parts).strip()
    return ''


def image_bytes(data_url):
    """Accept both a bare base64 string and a data: URL."""
    if not isinstance(data_url, str) or not data_url:
        raise LunaError('no_image')
    payload = data_url.split(',', 1)[1] if data_url.startswith('data:') else data_url
    try:
        base64.b64decode(payload, validate=True)
    except (binascii.Error, ValueError) as exc:
        raise LunaError('bad_image') from exc
    return payload


def translators(base, timeout=10.0):
    payload = _call(base, '/api/list/translator', timeout=timeout)
    result = []
    if isinstance(payload, list):
        for item in payload:
            if isinstance(item, dict) and item.get('id'):
                result.append({'id': str(item['id']), 'name': str(item.get('name', ''))})
    return result


def translate_text(base, text, translator=None, timeout=DEFAULT_TIMEOUT):
    params = {'text': text}
    if translator:
        params['id'] = translator
    payload = _call(base, '/api/translate', params=params, timeout=timeout)
    if isinstance(payload, dict) and payload.get('error'):
        raise LunaError('translate_error')
    if isinstance(payload, dict) and isinstance(payload.get('result'), str):
        return payload['result'].strip()
    return ''


def translate_image(cfg, image_url):
    """Screenshot -> OCR -> translate, in upstream()'s result shape."""
    base = (cfg.get('base_url') or '').strip()
    if not base:
        return {'translation': None, 'translation_status': 'not_configured'}
    timeout = cfg.get('timeout_seconds') or DEFAULT_TIMEOUT
    try:
        timeout = float(timeout)
    except (TypeError, ValueError):
        timeout = DEFAULT_TIMEOUT
    translator = (cfg.get('translator') or '').strip() or None
    try:
        image = image_bytes(image_url)
    except LunaError as exc:
        return {'translation': None, 'translation_status': 'api_error', 'error': str(exc)}
    try:
        source = ocr_text(_call(base, '/api/ocr', body={'image': image}, timeout=timeout))
    except LunaError as exc:
        return _failure(exc)
    if not source:
        return {'translation': None, 'translation_status': 'empty'}
    try:
        result = translate_text(base, source, translator, timeout)
    except LunaError as exc:
        return _failure(exc)
    if not result:
        return {'translation': None, 'translation_status': 'api_error', 'error': 'empty_translation'}
    return {'translation': result, 'translation_status': 'translated'}


def translate_only(cfg, text):
    """Text already recognised on the console: skip Luna's OCR, translate it.

    This is the on-device-OCR path: the Vita sends the recognised line instead of
    a screenshot, so only /api/translate is used.
    """
    base = (cfg.get('base_url') or '').strip()
    if not base:
        return {'translation': None, 'translation_status': 'not_configured'}
    text = (text or '').strip()
    if not text:
        return {'translation': None, 'translation_status': 'empty'}
    try:
        timeout = float(cfg.get('timeout_seconds') or DEFAULT_TIMEOUT)
    except (TypeError, ValueError):
        timeout = DEFAULT_TIMEOUT
    translator = (cfg.get('translator') or '').strip() or None
    try:
        result = translate_text(base, text, translator, timeout)
    except LunaError as exc:
        return _failure(exc)
    if not result:
        return {'translation': None, 'translation_status': 'api_error', 'error': 'empty_translation'}
    return {'translation': result, 'translation_status': 'translated', 'source': text}


def _failure(exc):
    """Mirror the error shape server.upstream() already produces."""
    status = exc.http_status
    code = 'luna_unreachable' if str(exc) == 'unreachable' else str(exc)
    return {'translation': None, 'translation_status': 'api_error',
            'error': code, 'http_status': status}


def probe(cfg, timeout=10.0):
    """Cheap reachability check for the settings UI: (ok, translators_or_reason)."""
    base = (cfg.get('base_url') or '').strip()
    if not base:
        return False, 'no_base_url'
    try:
        return True, translators(base, timeout)
    except LunaError as exc:
        return False, str(exc)
