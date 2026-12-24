#!/usr/bin/env python3
"""Prueba de extremo a extremo del servidor. Uso: test_api.py <binario>"""
import json, os, shutil, socket, struct, subprocess, sys, tempfile, time, urllib.parse, urllib.request, urllib.error

tmp = os.path.realpath(tempfile.mkdtemp())
rw, ro = tmp + "/data", tmp + "/ro"
os.mkdir(rw); os.mkdir(ro)
open(ro + "/fijo.txt", "w").write("x")
open(tmp + "/secreto", "w").write("no")
os.symlink(tmp + "/secreto", rw + "/enlace")
p = subprocess.Popen([sys.argv[1]], stdout=subprocess.PIPE, text=True, env=dict(os.environ, BRIDGE_ROOT=rw, BRIDGE_RO=ro))
BASE = "http://127.0.0.1:8080"

def pin():
    return p.stdout.readline().split()[1]

def call(path, body=None, token=None, method=None):
    req = urllib.request.Request(BASE + path, data=body.encode() if body else None, method=method)
    if token:
        req.add_header("Authorization", "Bearer " + token)
    try:
        with urllib.request.urlopen(req, timeout=5) as r:
            return r.status, r.read().decode()
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode()

def q(route, **kw):
    return route + "?" + urllib.parse.urlencode(kw, quote_via=urllib.parse.quote)

def files_tests(tk):
    def post(route, **kw):
        return call(q("/api/" + route, **kw), token=tk, method="POST")[0]
    def get(route, **kw):
        code, body = call(q("/api/" + route, **kw), token=tk)
        return code, json.loads(body)
    def fetch(url, rng=None):
        r = urllib.request.Request(BASE + url, headers={"Range": rng} if rng else {})
        try:
            with urllib.request.urlopen(r, timeout=20) as a:
                return a.status, a.read()
        except urllib.error.HTTPError as e:
            return e.code, e.read()
    host = "127.0.0.1:8080"
    def upload(path, data, offset=0, declared=None):
        s = socket.create_connection(("127.0.0.1", 8080), timeout=20)
        n = len(data) if declared is None else declared
        s.sendall(("POST %s HTTP/1.1\r\nHost: %s\r\nAuthorization: Bearer %s\r\nContent-Length: %d\r\n\r\n"
                   % (q("/api/upload", path=path, offset=offset), host, tk, n)).encode() + data)
        if declared is not None:
            time.sleep(0.3); s.close(); time.sleep(0.3); return 0
        out = s.recv(100); s.close()
        return int(out.split()[1])

    assert [r["path"] for r in get("roots")[1]["roots"]] == [rw, ro]
    big = os.urandom(3_000_000)
    name = rw + "/juego ñ.bin"
    upload(name, big[:1000000], declared=len(big))             # conexion cortada
    have = get("upload", path=name)[1]["offset"]
    assert have == 1000000 and not os.path.exists(name)
    assert upload(name, big[5:], offset=5) == 409
    assert upload(name, big[have:], offset=have) == 200
    assert open(name, "rb").read() == big
    assert upload(name, b"otro") == 409, "no se sobrescribe"
    assert upload(ro + "/x", b"1") == 403
    assert upload(tmp + "/x", b"1") == 403
    url = get_ticket = json.loads(call(q("/api/ticket", path=name), token=tk, method="POST")[1])["url"]
    assert fetch(url) == (200, big)
    assert fetch(url, "bytes=2999990-") == (206, big[-10:])
    assert fetch(url, "bytes=10-19") == (206, big[10:20])
    assert fetch(url, "bytes=9999999-")[0] == 416
    assert fetch("/dl?t=falso")[0] == 401
    for bad in (tmp + "/secreto", rw + "/../secreto", rw + "/enlace", rw + "//x", "/etc/passwd", rw + "x"):
        assert post("ticket", path=bad) in (403, 404), bad
    assert post("mkdir", path=rw + "/sub") == 200
    assert post("copy", path=name, to=rw + "/sub/copia.bin") == 200
    for _ in range(100):
        if get("jobs")[1]["jobs"][-1]["state"] == "lista": break
        time.sleep(0.05)
    assert open(rw + "/sub/copia.bin", "rb").read() == big
    assert post("delete", path=rw + "/sub") == 409
    assert post("delete", path=rw) == 403
    assert post("delete", path=ro + "/fijo.txt") == 403
    assert post("move", path=rw + "/sub/copia.bin", to=rw + "/sub/nuevo.bin") == 200
    assert post("move", path=rw + "/sub/nuevo.bin", to=name) == 409
    assert [e["name"] for e in get("search", path=rw, q="NUE")[1]["entries"]] == ["nuevo.bin"]
    assert "enlace" not in [e["name"] for e in get("files", path=rw)[1]["entries"]]
    assert post("delete", path=rw + "/sub/nuevo.bin") == 200 and post("delete", path=rw + "/sub") == 200
    if os.environ.get("BRIDGE_PKG"):
        shutil.copy(os.environ["BRIDGE_PKG"], rw + "/a.pkg")
        info = get("pkginfo", path=rw + "/a.pkg")[1]
        assert info["titleId"] == "PSBR00001" and info["title"] == "PS4 BRIDGE", info
        print("PKG:", info)
    open(rw + "/roto.pkg", "wb").write(b"\x7fCNT" + b"\xff" * 200)
    assert get("pkginfo", path=rw + "/roto.pkg")[0] == 200
    s = socket.create_connection(("127.0.0.1", 8080), timeout=20)
    s.sendall(("GET /api/speed HTTP/1.1\r\nHost: %s\r\nAuthorization: Bearer %s\r\n\r\n" % (host, tk)).encode())
    total = b""
    while True:
        chunk = s.recv(1 << 20)
        if not chunk: break
        total += chunk
    assert len(total.split(b"\r\n\r\n", 1)[1]) == 8 << 20
    assert call("/api/sink", "x" * 500000, token=tk)[0] == 200
    assert get("network")[0] == 200 and call("/api/ping", token=tk)[0] == 200
    return url

def raw(data):
    s = socket.create_connection(("127.0.0.1", 8080), timeout=8)
    s.sendall(data)
    out = s.recv(64)
    s.close()
    return out

try:
    first = pin()
    assert "PS4" in call("/")[1]
    assert call("/app.js")[0] == 200 and call("/style.css")[0] == 200
    assert call("/api/status")[0] == 401
    assert call("/api/status", token="0" * 64)[0] == 401
    assert call("/../etc/passwd")[0] == 404
    wrong = "000000" if first != "000000" else "111111"
    assert call("/api/pair", json.dumps({"pin": wrong}, separators=(",", ":")))[0] == 401
    assert call("/api/pair", "x")[0] == 400
    code, body = call("/api/pair", '{"pin":"%s"}' % first)
    assert code == 200
    token = json.loads(body)["token"]
    second = pin()
    assert call("/api/pair", '{"pin":"%s"}' % first)[0] == 401, "el PIN no debe reutilizarse"
    for path in ("/api/status", "/api/probe", "/api/log"):
        code, body = call(path, token=token)
        assert code == 200, path
        json.loads(body)
    assert b" 403 " in raw(b"GET / HTTP/1.1\r\nHost: malo.example\r\n\r\n")
    assert b" 413 " in raw(b"POST /api/pair HTTP/1.1\r\nHost: a\r\nContent-Length: 999999\r\n\r\n")
    assert b" 400 " in raw(b"basura\r\n\r\n")
    assert b" 413 " in raw(b"GET / HTTP/1.1\r\nX: " + b"a" * 9000)
    url = files_tests(token)
    assert call("/api/logout", token=token, method="POST")[0] == 200
    assert call(url)[0] == 401, "cerrar sesion anula los enlaces"
    assert call("/api/status", token=token)[0] == 401
    codes = [call("/api/pair", '{"pin":"%s"}' % ("000000" if second != "000000" else "111111"))[0] for _ in range(6)]
    assert codes[-1] == 429, codes
    print("TODAS LAS PRUEBAS PASARON")
finally:
    p.kill()
    shutil.rmtree(tmp)
