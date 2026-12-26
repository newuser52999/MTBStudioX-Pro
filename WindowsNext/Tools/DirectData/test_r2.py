import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import optional_r2 as r2


class Transfer(unittest.TestCase):
    @patch('http.client.HTTPSConnection')
    def test_transport(self, connection):
        url = 'https://' + 'a'*32 + '.r2.cloudflarestorage.com/b/k?X-Amz-Signature=fixture'
        response = connection.return_value.getresponse.return_value
        response.status = 200
        response.length = None
        sample = Path(__file__).with_name('example.jsonl')
        response.read.return_value = sample.read_bytes()
        with TemporaryDirectory() as folder, patch.dict(os.environ, MTB_R2_GET=url, MTB_R2_PUT=url):
            dst = Path(folder)/'copy.jsonl'
            with patch('sys.argv', ['r2', 'push', str(sample)]):
                with patch('builtins.input', return_value='n'):
                    r2.main()
                connection.assert_not_called()
                with patch('builtins.input', return_value='y'):
                    r2.main()
                self.assertEqual(connection.return_value.request.call_args.kwargs['body'], sample.read_bytes())
            with patch('sys.argv', ['r2', 'pull', str(dst)]):
                r2.main()
                self.assertEqual(sample.read_bytes(), dst.read_bytes())
                with self.assertRaises(FileExistsError):
                    r2.main()
                response.status = 302
                with self.assertRaises(OSError):
                    r2.main()

    def test_loopback(self):
        import http.client
        from http.server import BaseHTTPRequestHandler, HTTPServer
        from threading import Thread

        sample = Path(__file__).with_name('example.jsonl').read_bytes()
        received = []

        class Endpoint(BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

            def do_PUT(self):
                received.append((self.path, self.headers.get('If-None-Match'),
                                 self.rfile.read(int(self.headers['Content-Length']))))
                self.send_response(204)
                self.end_headers()

            def do_GET(self):
                self.send_response(200)
                # Even a valid JSONL prefix must be rejected after a short read.
                self.send_header('Content-Length', str(len(sample) + int(self.path.startswith('/b/short'))))
                self.end_headers()
                self.wfile.write(received[0][2])

        url = 'https://' + 'b'*32 + '.r2.cloudflarestorage.com/b/k?X-Amz-Signature=fixture'
        with HTTPServer(('127.0.0.1', 0), Endpoint) as server:
            worker = Thread(target=server.serve_forever, daemon=True)
            worker.start()
            try:
                def local(host, timeout):
                    self.assertEqual(host, 'b'*32 + '.r2.cloudflarestorage.com')
                    return http.client.HTTPConnection(*server.server_address, timeout=timeout)

                with patch('http.client.HTTPSConnection', local), patch.dict(
                        os.environ, MTB_R2_PUT=url, MTB_R2_GET=url):
                    r2.transfer('PUT', r2.parse(sample), create_only=True)
                    self.assertEqual(received, [('/b/k?X-Amz-Signature=fixture', '*', sample)])
                    self.assertEqual(r2.parse(r2.transfer('GET')), sample)
                    os.environ['MTB_R2_GET'] = url.replace('/b/k', '/b/short')
                    with self.assertRaises(ValueError):
                        r2.transfer('GET')
            finally:
                server.shutdown()
                worker.join()

    def test_limits(self):
        with patch.dict(os.environ, MTB_R2_GET='https://example.com/b/k?X-Amz-Signature=fixture'):
            with self.assertRaises(ValueError):
                r2.transfer('GET')
        for raw in (b'{}', b'{"a":0,"a":1}', b'x'*(r2.LIMIT+1)):
            with self.assertRaises(ValueError):
                r2.parse(raw)


if __name__ == '__main__':
    unittest.main()
