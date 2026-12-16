"""Round-trip the existing compiler's owned native-control manifest.

A manifest is an explicit compiler export, not recovered machine code.
"""


def controls_from_manifest(document):
    from .native_controls import manifest
    if type(document) is not dict or set(document) != {'schema','version','controls'} or document['schema'] != 'skell-native-controls':
        raise ValueError('invalid native-control manifest')
    version, rows = document['version'], document['controls']
    if type(version) is not int or version not in (1,2) or type(rows) is not list or not 1 <= len(rows) <= (64 if version == 1 else 128):
        raise ValueError('unsupported manifest version or control count')
    lines = [f'skell-native {version}']
    fields = {'key','id','title','low','high','initial','skew','steps','units','flags'}
    for row in rows:
        if type(row) is not dict or set(row) != fields:
            raise ValueError('invalid control fields')
        for field in fields - {'id','steps'}:
            if type(row[field]) is not str or len(row[field]) > 64 or any(c in row[field] for c in '\r\n\t"\\'):
                raise ValueError('invalid control text')
        if type(row['id']) is not int or not 1 <= row['id'] < 2**31 or type(row['steps']) is not int or not 0 <= row['steps'] <= 65535:
            raise ValueError('invalid control integer')
        line = 'parameter {key} {id} "{title}" {low} {high} {initial} {skew}'.format(**row)
        if version == 2:
            line += ' {steps} "{units}" {flags}'.format(**row)
        lines.append(line)
    source = '\n'.join(lines) + '\n'
    # Reuse the authoritative compiler validator; reject lossy normalization.
    if manifest(source) != document:
        raise ValueError('manifest does not round-trip exactly')
    return source
