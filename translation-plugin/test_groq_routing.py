"""Offline routing tests. Only generated dummy credentials; no API calls."""
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import groq_admin as admin

class RoutingTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root=Path(self.temp.name)
        p=patch.multiple(admin, CONFIG=root/'config.json', USAGE=root/'usage.json',
                         ROUTING=root/'routing.json', LOCK=root/'routing.lock')
        p.start()
        self.addCleanup(p.stop)
        self.a='gsk_'+'a'*40
        self.b='gsk_'+'b'*40
        self.c='gsk_'+'c'*40
        admin.atomic_json(admin.CONFIG, {'provider':'groq','base_url':'https://api.groq.com/openai/v1',
                                        'api_key':self.a,'api_keys':[self.a,self.b]})
    def test_order_and_add(self):
        def call():return admin.reserve(1,1)[0]
        self.assertEqual([call(),call()],[self.a,self.b])
        admin.pool_change(b'A',self.c)
        self.assertEqual([call(),call(),call(),call()],[self.c,self.a,self.b,self.c])
        admin.pool_change(b'U',1)
        self.assertEqual(call(),self.a)
        self.assertEqual(call(),self.b)
    def test_no_estimated_local_quota(self):
        self.assertEqual(admin.reserve(100,768)[0],self.a)
        self.assertEqual(admin.reserve(100,768)[0],self.b)
    def test_provider_default_output_and_actual_usage(self):
        class Response:
            status_code=200
            def json(self):return {'usage':{'total_tokens':1234,'completion_tokens':1100}}
        key,seq=admin.reserve(100)
        self.assertEqual(key,self.a)
        event=admin.read_json(admin.ROUTING,{})['events'][-1]
        self.assertEqual(event['tokens'],100)
        self.assertIsNone(event['output'])
        admin.finish(seq,Response())
        event=admin.read_json(admin.ROUTING,{})['events'][-1]
        self.assertEqual((event['tokens'],event['output']),(1234,1100))
        self.assertEqual(admin.reserve(100)[0],self.b)
    def test_cooldown(self):
        class Response:
            status_code=429
            headers={'retry-after':'60'}
            def json(self):return {}
        with patch.object(admin.time,'time',return_value=1000):
            key,seq=admin.reserve(1,1)
            self.assertEqual(key,self.a)
            first=admin.finish(seq,Response())
            self.assertEqual(first['key_number'],1)
            self.assertEqual(first['retry_at'],1060)
            self.assertNotIn('all_keys_retry_at',first)
            key,seq=admin.reserve(1,1)
            self.assertEqual(key,self.b)
            self.assertEqual(admin.reserve(1,1)[0],self.b)
            second=admin.finish(seq,Response())
            self.assertEqual(second['key_number'],2)
            self.assertEqual(second['all_keys_retry_at'],1060)
            with self.assertRaisesRegex(admin.RoutingLimit,'all_keys_rate_limit_cooldown') as error:
                admin.reserve(1,1)
            self.assertEqual(error.exception.retry_at,1060)
        with patch.object(admin.time,'time',return_value=1061):
            self.assertEqual(admin.reserve(1,1)[0],self.a)

    def test_legacy_cooldown_migration(self):
        admin.atomic_json(admin.ROUTING,{'last':admin.identity(self.a),'blocked_until':1060})
        with patch.object(admin.time,'time',return_value=1000):
            self.assertEqual(admin.reserve(1,1)[0],self.b)
            self.assertEqual(admin.reserve(1,1)[0],self.b)
        state=admin.read_json(admin.ROUTING,{})
        self.assertNotIn('blocked_until',state)
        self.assertEqual(state['key_blocked_until'],{admin.identity(self.a):1060})

    def test_rate_diagnostics_bounded_and_redacted(self):
        class Response:
            status_code=429
            headers={'retry-after':'1002','x-ratelimit-limit-requests':'1000','x-ratelimit-reset-tokens':'7.5s'}
            def json(self):return {'error':{'code':'rate_limit_exceeded','message':'tokens per day (TPD): Limit 200,000, Used 199999, Requested 1800. secret gsk_private'}}
        stale=admin.USAGE.with_name('groq-usage-'+'0'*64+'.json')
        admin.atomic_json(stale,{})
        with patch.object(admin,'RATE_HISTORY',2):
            for _ in range(3):admin.record(self.a,Response())
        path=admin.USAGE.with_name('groq-rate-limits.json')
        history=admin.read_json(path,[])
        self.assertEqual(len(history),2)
        self.assertEqual(history[-1]['reason'],'TPD')
        self.assertEqual(history[-1]['quota_limit'],200000)
        self.assertEqual(history[-1]['quota_used'],199999)
        self.assertEqual(history[-1]['quota_requested'],1800)
        self.assertEqual(history[-1]['limit'],1000)
        self.assertNotIn('gsk_private',path.read_text())
        self.assertFalse(stale.exists())

if __name__=='__main__':unittest.main()
