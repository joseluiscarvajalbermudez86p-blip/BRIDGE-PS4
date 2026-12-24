#!/usr/bin/env python3
"""Prueba de extremo a extremo del servidor. Uso: test_api.py <binario>"""
import json, socket, subprocess, sys, urllib.request, urllib.error

p = subprocess.Popen([sys.argv[1]], stdout=subprocess.PIPE, text=True)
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
    assert call("/api/logout", token=token, method="POST")[0] == 200
    assert call("/api/status", token=token)[0] == 401
    codes = [call("/api/pair", '{"pin":"%s"}' % ("000000" if second != "000000" else "111111"))[0] for _ in range(6)]
    assert codes[-1] == 429, codes
    print("TODAS LAS PRUEBAS PASARON")
finally:
    p.kill()
