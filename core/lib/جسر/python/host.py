"""مضيف AUI 1.0 لبايثون: host.py <وحدة أو ملف.py>"""
import decimal, importlib, importlib.util, json, sys, traceback
SAFE = 2 ** 53
refs, counter = {}, [0]

def load(name):
    if name.endswith('.py'):
        spec = importlib.util.spec_from_file_location('arab_target', name)
        module = importlib.util.module_from_spec(spec); spec.loader.exec_module(module); return module
    return importlib.import_module(name)

def decode(v):
    if isinstance(v, list): return [decode(x) for x in v]
    if not isinstance(v, dict): return v
    tag = v.get('$aui')
    if tag == 'int': return int(v['v'])
    if tag == 'decimal': return decimal.Decimal(v['v'])
    if tag == 'ref': return refs[v['id']]
    if tag == 'map': return {k: decode(x) for k, x in v['v']}
    return {k: decode(x) for k, x in v.items()}

def encode(v, depth=0):
    if depth > 100: raise ValueError('بنية أعمق من الحد')
    if v is None or isinstance(v, (bool, str, float)): return v
    if isinstance(v, int): return v if -SAFE <= v <= SAFE else {'$aui': 'int', 'v': str(v)}
    if isinstance(v, decimal.Decimal): return {'$aui': 'decimal', 'v': format(v, 'f')}
    if isinstance(v, (list, tuple)): return [encode(x, depth + 1) for x in v]
    if isinstance(v, dict):
        out = {str(k): encode(x, depth + 1) for k, x in v.items()}
        return {'$aui': 'map', 'v': list(map(list, out.items()))} if '$aui' in out else out
    counter[0] += 1; refs[counter[0]] = v
    return {'$aui': 'ref', 'id': counter[0], 'type': type(v).__name__}

def lookup(root, path):
    for part in path.split('.'):
        if part.startswith('_'): raise AttributeError('اسم خاص: ' + part)
        root = getattr(root, part)
    return root

def dispatch(target, method, params):
    if method == 'aui.hello': return {'protocol': '1.0', 'language': 'python', 'version': sys.version.split()[0]}
    if method == 'rpc.list': return [n for n in dir(target) if not n.startswith('_') and callable(getattr(target, n))]
    if method == 'aui.release': refs.pop(params[0], None); return None
    if method == 'aui.call': return encode(lookup(refs[params[0]], params[1])(*decode(params[2:])))
    if method == 'aui.get': return encode(lookup(refs[params[0]], params[1]))
    value = lookup(target, method)
    return encode(value(*decode(params)) if callable(value) else value)

def serve(target, lines, send):
    for line in lines:
        try:
            request = json.loads(line); rid, method, params = request['id'], request['method'], request.get('params', [])
        except (ValueError, KeyError, TypeError):
            continue
        try:
            reply = json.dumps({'jsonrpc': '2.0', 'id': rid, 'result': dispatch(target, method, params)}, ensure_ascii=False, allow_nan=False)
        except BaseException as error:
            frames = traceback.format_exception(type(error), error, error.__traceback__)[-4:]
            reply = json.dumps({'jsonrpc': '2.0', 'id': rid, 'error': {'code': -32000, 'message': f'{type(error).__name__}: {error}', 'data': {'type': type(error).__name__, 'stack': ''.join(frames)[:4000]}}}, ensure_ascii=False)
        send(reply)

def main():
    out, sys.stdout = sys.stdout, sys.stderr  # print() في شيفرتك لا يفسد البروتوكول
    sys.stdin.reconfigure(encoding='utf-8'); out.reconfigure(encoding='utf-8', newline='\n'); sys.path.insert(0, '.')
    def send(text): out.write(text + '\n'); out.flush()
    serve(load(sys.argv[1]), sys.stdin, send)

main()
