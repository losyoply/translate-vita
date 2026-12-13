"""Offline image-only tests: no Groq calls or real credentials."""
import base64
import io
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from PIL import Image
from fastapi import HTTPException
import server
import prompt_store


class ImageTranslationTest(unittest.TestCase):
    def test_custom_prompt_hot_reload_and_reset(self):
        with tempfile.TemporaryDirectory() as d, patch.object(server,'PRIVATE',Path(d)), patch.object(server,'settings',return_value={'provider':'groq'}), patch.object(server,'upstream',return_value={'translation':'你好。','translation_status':'translated'}) as call:
            server.analyze(self.request())
            self.assertEqual(call.call_args.args[1],prompt_store.DEFAULT_PROMPT)
            prompt_store.save(Path(d),'請翻譯成台灣繁體中文。')
            server.analyze(self.request())
            self.assertEqual(call.call_args.args[1],'請翻譯成台灣繁體中文。')
            with self.assertRaises(ValueError):prompt_store.save(Path(d),'   ')
            with self.assertRaises(ValueError):prompt_store.save(Path(d),'x'*6001)
            self.assertEqual(prompt_store.load(Path(d)),'請翻譯成台灣繁體中文。')
            prompt_store.reset(Path(d))
            server.analyze(self.request())
            self.assertEqual(call.call_args.args[1],prompt_store.DEFAULT_PROMPT)

    def request(self, **options):
        buf=io.BytesIO()
        Image.new('L',(80,40),128).save(buf,format='PNG')
        return server.Analyze(image_base64=base64.b64encode(buf.getvalue()).decode(),**options)

    def test_legacy_mode_and_image_mode_are_identical(self):
        with patch.object(server,'settings',return_value={'provider':'groq'}), patch.object(server,'upstream',return_value={'translation':'你好。','translation_status':'translated'}) as call:
            for mode in ('ocr','image'):
                result=server.analyze(self.request(input_mode=mode,regions=[server.Region(bbox=[10,5,20,15])]))
                self.assertEqual(result['mode'],'image')
                self.assertEqual(result['translation_requests'],1)
                self.assertEqual(result['regions'][0]['translation'],'你好。')
                data=call.call_args.args[4].split(',',1)[1]
                with Image.open(io.BytesIO(base64.b64decode(data))) as im:
                    self.assertEqual(im.size,(40,30))
            self.assertEqual(call.call_count,2)

    def test_capture_only_does_not_call_ai(self):
        with patch.object(server,'upstream') as call:
            result=server.analyze(self.request(translate=False))
            self.assertEqual(result['translation_requests'],0)
            call.assert_not_called()

    def test_bad_region_rejected(self):
        with patch.object(server,'settings',return_value={'provider':'groq'}), patch.object(server,'upstream') as call:
            with self.assertRaises(HTTPException):server.analyze(self.request(regions=[server.Region(bbox=[79,0,20,20])]))
            call.assert_not_called()

    def test_multimodal_request_and_routing(self):
        cfg={'provider':'groq','base_url':'https://api.groq.com/openai/v1','model':'qwen/qwen3.8-27b','api_key':'dummy','timeout_seconds':45}
        class Response:
            status_code=200
            def raise_for_status(self):pass
            def json(self):return {'choices':[{'finish_reason':'stop','message':{'content':'你好。'}}]}
        with patch.object(server.groq_admin,'reserve',return_value=('dummy-routed',1)), patch.object(server.groq_admin,'finish'),patch.object(server.groq_admin,'record'),patch.object(server.requests,'post',return_value=Response()) as post:
            result=server.upstream(cfg,server.IMAGE_PROMPT,{},'low','data:image/png;base64,dummy')
            self.assertEqual(result['translation'],'你好。')
            self.assertEqual(post.call_args.kwargs['headers']['Authorization'],'Bearer dummy-routed')
            self.assertEqual(post.call_args.kwargs['json']['messages'][1]['content'][1]['type'],'image_url')
            self.assertFalse(post.call_args.kwargs['allow_redirects'])

    def test_groq_uses_provider_output_default_for_all_efforts(self):
        cfg={'provider':'groq','base_url':'https://api.groq.com/openai/v1','model':'qwen/qwen3.8-27b','api_key':'dummy','timeout_seconds':45}
        class Response:
            status_code=200
            def raise_for_status(self):pass
            def json(self):return {'choices':[{'finish_reason':'stop','message':{'content':'你好。'}}]}
        with patch.object(server.groq_admin,'reserve',return_value=('dummy-routed',1)) as reserve, patch.object(server.groq_admin,'finish'), patch.object(server.groq_admin,'record'), patch.object(server.requests,'post',return_value=Response()) as post:
            for effort in ('none','low','medium','high'):
                with self.subTest(effort=effort):
                    result=server.upstream(cfg,server.IMAGE_PROMPT,{},effort,'data:image/png;base64,dummy')
                    self.assertEqual(result['translation_status'],'translated')
                    payload=post.call_args.kwargs['json']
                    self.assertEqual(payload['reasoning_effort'],effort)
                    self.assertNotIn('max_tokens',payload)
                    self.assertNotIn('max_completion_tokens',payload)
                    self.assertEqual(len(reserve.call_args.args),1)

    def test_groq_error_metadata(self):
        cfg={'provider':'groq','base_url':'https://api.groq.com/openai/v1','model':'qwen/qwen3.8-27b','api_key':'dummy','timeout_seconds':45}
        class Response:
            status_code=429
        meta={'key_number':2,'rate_reason':'TPD','retry_at':12345}
        with patch.object(server.groq_admin,'reserve',return_value=('dummy-routed',1)), patch.object(server.groq_admin,'finish',return_value=meta),patch.object(server.groq_admin,'record'),patch.object(server.requests,'post',return_value=Response()):
            result=server.upstream(cfg,server.IMAGE_PROMPT,{},'low','data:image/png;base64,dummy')
            self.assertEqual(result['http_status'],429)
            self.assertEqual({k:result[k] for k in meta},meta)
        with patch.object(server.groq_admin,'reserve',side_effect=server.groq_admin.RoutingLimit('all_keys_rate_limit_cooldown',12345)),patch.object(server.requests,'post') as post:
            result=server.upstream(cfg,server.IMAGE_PROMPT,{},'low','data:image/png;base64,dummy')
            self.assertEqual(result['retry_at'],12345)
            post.assert_not_called()

    def test_output_limit_metadata(self):
        cfg={'provider':'groq','base_url':'https://api.groq.com/openai/v1','model':'qwen/qwen3.8-27b','api_key':'dummy','timeout_seconds':45}
        class Response:
            status_code=200
            def raise_for_status(self):pass
            def json(self):return {'choices':[{'finish_reason':'length','message':{'content':'partial'}}]}
        with patch.object(server.groq_admin,'reserve',return_value=('dummy-routed',1)),patch.object(server.groq_admin,'finish'),patch.object(server.groq_admin,'record'),patch.object(server.requests,'post',return_value=Response()):
            result=server.upstream(cfg,server.IMAGE_PROMPT,{},'low','data:image/png;base64,dummy')
            self.assertTrue(result['output_limited'])
            self.assertTrue(result['lower_effort_available'])
            self.assertIsNone(result['translation'])

    def test_custom_vision_does_not_use_groq_routing(self):
        cfg={'provider':'custom','base_url':'https://example.invalid/v1','model':'vision-test','api_key':'custom-test','timeout_seconds':45}
        class Response:
            def raise_for_status(self):pass
            def json(self):return {'choices':[{'finish_reason':'stop','message':{'content':'你好。'}}]}
        with patch.object(server,'settings',return_value=cfg), patch.object(server.groq_admin,'reserve') as reserve, patch.object(server.groq_admin,'record') as record, patch.object(server.requests,'post',return_value=Response()) as post:
            self.assertTrue(server.status()['translation_configured'])
            result=server.analyze(self.request())
            self.assertEqual(result['regions'][0]['translation'],'你好。')
            reserve.assert_not_called()
            record.assert_not_called()
            self.assertEqual(post.call_args.args[0],'https://example.invalid/v1/chat/completions')
            self.assertEqual(post.call_args.kwargs['headers']['Authorization'],'Bearer custom-test')
            payload=post.call_args.kwargs['json']
            self.assertEqual(payload['model'],'vision-test')
            self.assertNotIn('reasoning_effort',payload)
            self.assertNotIn('reasoning_format',payload)
            self.assertEqual(payload['messages'][1]['content'][1]['type'],'image_url')
            self.assertFalse(post.call_args.kwargs['allow_redirects'])

    def test_custom_extra_parameters_are_independent_of_psv_effort(self):
        cfg={'provider':'custom','base_url':'https://example.invalid/v1','model':'vision-test','api_key':'custom-test','timeout_seconds':45}
        class Response:
            def raise_for_status(self):pass
            def json(self):return {'choices':[{'finish_reason':'stop','message':{'content':'你好。'}}]}
        cases=[{}, {'reasoning_effort':'low','temperature':0.2}, {'enable_thinking':False,'max_tokens':2048}, {'thinking_budget':512,'top_p':0.9,'chat_template_kwargs':{'enable_thinking':True}}]
        with patch.object(server.requests,'post',return_value=Response()) as post:
            for extra in cases:
                for effort in ('none','low','medium','high'):
                    with self.subTest(extra=extra,effort=effort):
                        result=server.upstream(dict(cfg,extra_parameters=extra),server.IMAGE_PROMPT,{},effort,'data:image/png;base64,dummy')
                        self.assertEqual(result['translation_status'],'translated')
                        body=post.call_args.kwargs['json']
                        self.assertEqual({k:v for k,v in body.items() if k not in ('model','messages','stream')},extra)
                        result=server.upstream(dict(cfg,extra_parameters=extra,psv_reasoning_effort=True),server.IMAGE_PROMPT,{},effort,'data:image/png;base64,dummy')
                        self.assertEqual(result['translation_status'],'translated')
                        body=post.call_args.kwargs['json']
                        self.assertEqual({k:v for k,v in body.items() if k not in ('model','messages','stream')},{**extra,'reasoning_effort':effort})
            post.reset_mock()
            for invalid in ([],{'model':'other'},{'messages':[]},{'stream':True},{'temperature':float('nan')}):
                result=server.upstream(dict(cfg,extra_parameters=invalid),server.IMAGE_PROMPT,{},'low','data:image/png;base64,dummy')
                self.assertEqual(result['error'],'invalid_extra_parameters')
            post.assert_not_called()

if __name__=='__main__':unittest.main()
