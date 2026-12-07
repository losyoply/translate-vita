import json
import socket
import struct
import tempfile
import threading
import unittest
from unittest.mock import patch
from pathlib import Path
from PIL import Image
import receiver
import subtitle_bitmap as bitmap

class PanelTest(unittest.TestCase):
    def test_pages_and_match(self):
        analysis={'regions':[{'translation':'嗯～天氣真好。\n真是個適合舉行入學典禮的好日子呢。'}, {'translation':'自動播放'}]}
        pages=bitmap.render_pages(analysis)
        self.assertEqual(len(pages),1)
        self.assertEqual(len(pages[0]),15552)
        im=Image.frombytes('1',(864,144),pages[0])
        self.assertIsNotNone(im.getbbox())
        self.assertEqual(len(bitmap.render_pages({'regions':[{'translation':'測試'*600}]})),4)
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);(p/'native-test.json').write_text(json.dumps({'sequence':123}))
            (p/'native-test.result.json').write_text(json.dumps({'status':'ready','analysis':analysis}))
            def request(job):
                a,b=socket.socketpair();a.settimeout(2);b.settimeout(2)
                with a,b:
                    t=threading.Thread(target=receiver.handle_result,args=(b,'x'*64,p))
                    t.start();a.sendall(struct.pack('!64sI',b'x'*64,job))
                    header=receiver.read_exact(a,2)
                    raw=receiver.read_exact(a,header[1]*bitmap.PAGE_BYTES) if header[:1]==b'R' else b''
                    t.join(2);self.assertFalse(t.is_alive())
                    return header,raw
            self.assertEqual(request(123),(b'R\x01',pages[0]))
            self.assertEqual(request(456),(b'P\x00',b''))
            # A known capture should still benefit from the PR's long poll.
            (p/'native-test.result.json').unlink()
            self.assertIsNone(receiver.result_reply(p,123,False,None))
            def finish(_seconds):
                (p/'native-test.result.json').write_text(json.dumps({'status':'ready','analysis':analysis}))
            with patch('receiver.time.sleep',side_effect=finish) as wait:
                self.assertEqual(request(123),(b'R\x01',pages[0]))
                wait.assert_called_once()
            (p/'native-test.result.json').unlink()
            with patch('receiver.RESULT_LONG_POLL',0):
                self.assertEqual(request(123),(b'P\x00',b''))

if __name__=='__main__':unittest.main()
