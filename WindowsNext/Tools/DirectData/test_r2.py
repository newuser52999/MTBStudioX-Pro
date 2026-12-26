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

    def test_limits(self):
        with patch.dict(os.environ, MTB_R2_GET='https://example.com/b/k?X-Amz-Signature=fixture'):
            with self.assertRaises(ValueError):
                r2.transfer('GET')
        for raw in (b'{}', b'{"a":0,"a":1}', b'x'*(r2.LIMIT+1)):
            with self.assertRaises(ValueError):
                r2.parse(raw)


if __name__ == '__main__':
    unittest.main()
