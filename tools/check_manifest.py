# Checks packaging/recomplauncher.json against RecompLauncher's schema (a JSON Schema draft-07 subset:
# what that schema uses). No packages needed (jsonschema isn't installed and nothing gets installed).
#   python -I tools/check_manifest.py [manifest] [schema]
# Exit 0 = passes; else each problem is printed with its place in the file.
import json
import re
import sys

ROOT = __file__.replace('\\', '/').rsplit('/tools/', 1)[0]
manifest_path = sys.argv[1] if len(sys.argv) > 1 else ROOT + '/packaging/recomplauncher.json'
schema_path = sys.argv[2] if len(sys.argv) > 2 else ROOT + '/../_shared/recomplauncher-docs/recomplauncher.schema.json'

schema = json.load(open(schema_path, encoding='utf-8'))


def resolve(ref):
    node = schema
    for part in ref.lstrip('#/').split('/'):
        node = node[part.replace('~1', '/').replace('~0', '~')]
    return node


def type_ok(value, t):
    if isinstance(t, list):
        return any(type_ok(value, x) for x in t)
    return {
        'object': isinstance(value, dict),
        'array': isinstance(value, list),
        'string': isinstance(value, str),
        'boolean': isinstance(value, bool),
        'integer': isinstance(value, int) and not isinstance(value, bool),
        'number': isinstance(value, (int, float)) and not isinstance(value, bool),
        'null': value is None,
    }[t]


def check(value, s, where, errors):
    if s is True or s == {}:
        return
    if s is False:
        errors.append(f'{where}: not allowed')
        return
    if '$ref' in s:
        check(value, resolve(s['$ref']), where, errors)
    if 'type' in s and not type_ok(value, s['type']):
        errors.append(f'{where}: should be {s["type"]}, is {type(value).__name__}')
        return
    if 'const' in s and value != s['const']:
        errors.append(f'{where}: should be {s["const"]!r}')
    if 'enum' in s and value not in s['enum']:
        errors.append(f'{where}: {value!r} not one of {s["enum"]}')
    if isinstance(value, str):
        if 'minLength' in s and len(value) < s['minLength']:
            errors.append(f'{where}: shorter than {s["minLength"]}')
        if 'pattern' in s and not re.search(s['pattern'], value):
            errors.append(f'{where}: {value!r} does not match {s["pattern"]}')
    if isinstance(value, (int, float)) and not isinstance(value, bool):
        if 'minimum' in s and value < s['minimum']:
            errors.append(f'{where}: below {s["minimum"]}')
        if 'maximum' in s and value > s['maximum']:
            errors.append(f'{where}: above {s["maximum"]}')
        if 'exclusiveMinimum' in s and value <= s['exclusiveMinimum']:
            errors.append(f'{where}: not above {s["exclusiveMinimum"]}')
    if isinstance(value, list):
        if 'minItems' in s and len(value) < s['minItems']:
            errors.append(f'{where}: fewer than {s["minItems"]} items')
        if 'maxItems' in s and len(value) > s['maxItems']:
            errors.append(f'{where}: more than {s["maxItems"]} items')
        if s.get('uniqueItems'):
            seen = [json.dumps(v, sort_keys=True) for v in value]
            if len(seen) != len(set(seen)):
                errors.append(f'{where}: items repeat')
        if 'items' in s:
            for i, v in enumerate(value):
                check(v, s['items'], f'{where}[{i}]', errors)
        if 'contains' in s and not any(not sub(v, s['contains']) for v in value):
            errors.append(f'{where}: no item matches "contains"')
    if isinstance(value, dict):
        for r in s.get('required', []):
            if r not in value:
                errors.append(f'{where}: missing "{r}"')
        props = s.get('properties', {})
        for k, v in value.items():
            if k in props:
                check(v, props[k], f'{where}.{k}', errors)
            elif 'additionalProperties' in s:
                ap = s['additionalProperties']
                if ap is False:
                    errors.append(f'{where}: unknown key "{k}"')
                elif isinstance(ap, dict):
                    check(v, ap, f'{where}.{k}', errors)
            if 'propertyNames' in s:
                check(k, s['propertyNames'], f'{where} key "{k}"', errors)
    for part in s.get('allOf', []):
        check(value, part, where, errors)
    if 'anyOf' in s:
        tries = [sub(value, part) for part in s['anyOf']]
        if all(tries):
            errors.append(f'{where}: matches none of anyOf ({"; ".join(t[0] for t in tries)})')
    if 'oneOf' in s:
        n = sum(1 for part in s['oneOf'] if not sub(value, part))
        if n != 1:
            errors.append(f'{where}: matches {n} of oneOf')
    if 'not' in s and not sub(value, s['not']):
        errors.append(f'{where}: matches "not"')
    if 'if' in s:
        if not sub(value, s['if']):
            if 'then' in s:
                check(value, s['then'], where, errors)
        elif 'else' in s:
            check(value, s['else'], where, errors)


def sub(value, s):
    e = []
    check(value, s, '', e)
    return e


manifest = json.load(open(manifest_path, encoding='utf-8'))
errors = []
check(manifest, schema, '$', errors)
if errors:
    print(f'{manifest_path}: {len(errors)} problem(s)')
    for e in errors:
        print('  ' + e)
    sys.exit(1)
print(f'{manifest_path}: passes the schema')
