"""Optional manual R2 transport for selected WindowsNext reference files."""
import argparse
import json
import os
from pathlib import Path
import re
import sys

LIMIT = 4 * 1024 * 1024
FIELDS = ('id', 'kind', 'title', 'summary', 'content', 'source_ref', 'evidence_ref')
KINDS = ('formula', 'algorithm', 'source-reference', 'benchmark', 'failure-lesson', 'design-decision')
SCHEMA = 'mtb.knowledge.1'


def unique(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError('duplicate JSON key')
    return result


def validate(record):
    if not isinstance(record, dict) or set(record) != {*FIELDS, 'schema', 'tags'}:
        raise ValueError('unexpected fields')
    if record['schema'] != SCHEMA or record['kind'] not in KINDS:
        raise ValueError('unknown schema or kind')
    tags = record['tags']
    if not isinstance(tags, list) or len(tags) > 63:
        raise ValueError('invalid tags')
    values = [record[k] for k in FIELDS] + tags
    limits = [185, 32, 512, 4096, 65536, 2048, 4096] + [128]*len(tags)
    for i, (v, maximum) in enumerate(zip(values, limits)):
        if not isinstance(v, str) or (i != 6 and not v.strip()) or len(v.encode()) > maximum:
            raise ValueError('empty or oversized field')
        if re.search(r'[\x00-\x08\x0b\x0c\x0e-\x1f\x7f-\x9f]', v):
            raise ValueError('control character')
    if len(set(t.casefold() for t in tags)) != len(tags):
        raise ValueError('duplicate tag')
    if sum(len(values[i].encode()) for i in (3, 4, 6)) + 4 > 65536:
        raise ValueError('reference too long')


def parse(data):
    if not data or len(data) > LIMIT or data.count(b'\n') > 256:
        raise ValueError('empty or oversized batch')
    lines = data.decode('utf8').removesuffix('\n').split('\n')
    if len(lines) > 256:
        raise ValueError('too many records')
    ids = set()
    for line in lines:
        row = json.loads(line, object_pairs_hook=unique)
        validate(row)
        if row['id'] in ids:
            raise ValueError('duplicate ID in batch')
        ids.add(row['id'])
    return data


def transfer(method, data=None, *, create_only=False):
    import http.client
    from urllib.parse import urlsplit, parse_qs
    url = urlsplit(os.environ.get('MTB_R2_'+method, ''))
    if (url.scheme != 'https' or url.fragment or 'X-Amz-Signature' not in parse_qs(url.query)
            or not re.fullmatch(r'[a-f0-9]{32}\.r2\.cloudflarestorage\.com', url.netloc)
            or not re.fullmatch(r'/[^/]+/.+', url.path)):
        raise ValueError('expected private R2 presigned object URL')
    conn = http.client.HTTPSConnection(url.netloc, timeout=15)
    try:
        headers = {'If-None-Match': '*'} if create_only and method == 'PUT' else {}
        conn.request(method, url.path+'?'+url.query, body=data, headers=headers)
        response = conn.getresponse()
        if response.status not in ((200,) if method == 'GET' else (200, 204)):
            raise OSError('R2 refused transfer')
        length = response.length
        if length is not None and length > LIMIT:
            raise ValueError('oversized response')
        payload = response.read(LIMIT+1)
        if len(payload) > LIMIT or (length is not None and len(payload) != length):
            raise ValueError('incomplete or oversized response')
        return payload
    except http.client.HTTPException:
        raise OSError('R2 transport error') from None
    finally:
        conn.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('push', 'pull'))
    parser.add_argument('file', type=Path)
    args = parser.parse_args()
    if args.action == 'push':
        with args.file.open('rb') as src:
            data = parse(src.read(LIMIT + 1))
        if input('Upload this file and replace the R2 target if present? [y/N] ').lower() == 'y':
            transfer('PUT', data)
    else:
        data = parse(transfer('GET'))
        with args.file.open('xb') as dst:
            dst.write(data)


if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, EOFError, RecursionError):
        sys.exit('Transfer failed. Check the JSONL, destination and temporary URL.')
