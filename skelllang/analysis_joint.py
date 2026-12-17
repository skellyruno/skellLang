"""Versioned DSP evidence references for independent Skelly engines.

A joint carries references, not weights, source, hidden labels or trust.
Only an independent evaluator can issue a separate qualification record.
"""
import hashlib
import json
import re

ENGINES = frozenset(('skelllang', 'skellvision', 'skellforge', 'skellmind', 'skellnative', 'skellcore'))
KINDS = frozenset(('dsp-observations', 'dsp-model-proposal', 'dsp-evaluation', 'visual-observation'))
SHA = re.compile(r'[0-9a-f]{64}\Z')
FIELDS = frozenset(('schema', 'engine', 'kind', 'artifact_sha256', 'input_sha256', 'producer_sha256'))


def validate_reference(record):
    if type(record) is not dict or set(record) != FIELDS:
        raise ValueError('unsupported joint fields')
    if record['schema'] != 'skell.joint-reference.v1':
        raise ValueError('unsupported joint schema')
    if type(record['engine']) is not str or record['engine'] not in ENGINES:
        raise ValueError('unsupported engine')
    if type(record['kind']) is not str or record['kind'] not in KINDS:
        raise ValueError('unsupported artifact kind')
    for field in ('artifact_sha256', 'input_sha256', 'producer_sha256'):
        value = record[field]
        if type(value) is not str or not SHA.fullmatch(value):
            raise ValueError('invalid content identity')
    return dict(record)


def make_reference(engine, kind, artifact, input_sha256, producer_sha256):
    if not isinstance(artifact, bytes) or not 0 < len(artifact) <= 2 * 1024 * 1024:
        raise ValueError('invalid artifact size or type')
    return validate_reference({'schema': 'skell.joint-reference.v1', 'engine': engine,
                               'kind': kind, 'artifact_sha256': hashlib.sha256(artifact).hexdigest(),
                               'input_sha256': input_sha256, 'producer_sha256': producer_sha256})


def verify_artifact(record, artifact):
    reference = validate_reference(record)
    if not isinstance(artifact, bytes) or not 0 < len(artifact) <= 2 * 1024 * 1024:
        raise ValueError('invalid artifact size or type')
    return hashlib.sha256(artifact).hexdigest() == reference['artifact_sha256']


def reference_id(record):
    raw = json.dumps(validate_reference(record), sort_keys=True, separators=(',', ':')).encode('ascii')
    return hashlib.sha256(raw).hexdigest()
