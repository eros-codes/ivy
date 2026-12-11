# Update 53: upload over Wi-Fi to the robot's own page (http://ivy.local/update).
#
# Two jobs in one file:
#   * as a PlatformIO extra script ([env:esp32s3_ota]) it makes the Upload button run this file;
#   * run by PlatformIO (or by hand) it sends firmware.bin, then waits until the robot is back and
#     has opened its page once - that is what keeps a new firmware ("on trial" until then).
#
# By hand:  python ota_upload.py --host=ivy.local --auth=ivy12345 .pio/build/esp32s3/firmware.bin
# A firmware before update 53 gets the file the old way (espota, its own port) - its page is too slow for it.
import base64
import json
import os
import socket
import sys
import time
import urllib.error
import urllib.request
import uuid


def die(msg):
    print("ota: " + msg)
    sys.exit(1)


def request(url, auth, data=None, ctype=None, timeout=10):
    req = urllib.request.Request(url, data=data, method="POST" if data is not None else "GET")
    req.add_header("Authorization", "Basic " + base64.b64encode(("ivy:" + auth).encode()).decode())
    if ctype:
        req.add_header("Content-Type", ctype)
    return urllib.request.urlopen(req, timeout=timeout)


def version(s):
    if s.get("fw") is None:
        return "<53"
    return "%s.%s" % (s["fw"], s["fix"]) if s.get("fix") else str(s["fw"])


def status(host, auth):
    try:
        with request("http://%s/status" % host, auth, timeout=4) as r:
            return json.loads(r.read().decode("utf-8", "replace"))
    except urllib.error.HTTPError as e:
        return "auth" if e.code == 401 else None
    except Exception:
        return None


def upload(host, auth, path, espota=None):
    if not os.path.isfile(path):
        die("%s not found - build first" % path)
    name, _, port = host.partition(":")
    try:
        ip = socket.gethostbyname(name) + (":" + port if port else "")
    except OSError:
        die("can't find %s on this network. Is the robot awake and on the same Wi-Fi? If this PC can't "
            "resolve .local names, put the robot's IP (WIFI on the page) in upload_port." % host)
    with open(path, "rb") as f:
        fw = f.read()
    before = status(ip, auth)
    if before == "auth":
        die("wrong password - put the page's password (WEBPASS) in upload_flags: --auth=...")
    if before is None:
        print("ota: %s (%s) doesn't answer /status yet - trying the upload anyway" % (host, ip))
    else:
        print("ota: %s (%s): update %s, up %s, internal RAM %s KB free"
              % (host, ip, version(before), before.get("up", "?"), before.get("ram", "?")))
    if isinstance(before, dict) and before.get("fw") is None and espota:
        send_espota(espota, ip.partition(":")[0], auth, path, len(fw))
    else:
        send_http(ip, auth, fw)

    # Back up? Opening /status once is what confirms a new firmware on trial.
    print("ota: waiting for the robot to come back ...")
    time.sleep(8)
    deadline = time.time() + 240
    while time.time() < deadline:
        s = status(host, auth) or status(ip, auth)
        if isinstance(s, dict):
            fw_no = s.get("fw")
            print("ota: back - update %s running, internal RAM %s KB free%s"
                  % (version(s), s.get("ram", "?"),
                     " (confirmed: it stays)" if fw_no is not None else ""))
            if fw_no is None:
                print("ota: NOTE this is a firmware before update 53 - the new one may have gone back (see the page's log)")
            return
        time.sleep(3)
    die("the robot didn't come back within 4 minutes. A new firmware that nobody reaches goes back to "
        "the previous one by itself after 5 minutes - then try again.")


def send_espota(espota, ip, auth, path, size):
    # A firmware before update 53: its own (fast) PlatformIO route, the one it always used.
    # (Its page takes the file too, but far too slowly for 5 MB.)
    import subprocess
    print("ota: firmware before update 53 - sending %d KB the old way (espota) ..." % (size // 1024))
    t0 = time.time()
    r = subprocess.call([sys.executable, espota, "-i", ip, "-p", "3232", "-a", auth, "-f", path, "-r"])
    if r != 0:
        die("espota failed (code %d). Windows firewall must let Python in (it did before)." % r)
    print("ota: sent (%.0f s)" % (time.time() - t0))


def send_http(hostport, auth, fw):
    import http.client
    boundary = "ivy" + uuid.uuid4().hex
    head = ("--%s\r\nContent-Disposition: form-data; name=\"fw\"; filename=\"firmware.bin\"\r\n"
            "Content-Type: application/octet-stream\r\n\r\n" % boundary).encode()
    tail = ("\r\n--%s--\r\n" % boundary).encode()
    host, _, port = hostport.partition(":")
    conn = http.client.HTTPConnection(host, int(port or 80), timeout=60)  # 60 s per piece, not for the whole file
    print("ota: sending %d KB ..." % (len(fw) // 1024))
    t0 = time.time()
    try:
        conn.putrequest("POST", "/update")
        conn.putheader("Authorization", "Basic " + base64.b64encode(("ivy:" + auth).encode()).decode())
        conn.putheader("Content-Type", "multipart/form-data; boundary=" + boundary)
        conn.putheader("Content-Length", str(len(head) + len(fw) + len(tail)))
        conn.endheaders()
        conn.send(head)
        step, shown = 16384, -1
        for i in range(0, len(fw), step):
            conn.send(fw[i:i + step])
            pct = (i + step) * 100 // len(fw)
            if pct // 10 != shown:
                shown = pct // 10
                print("ota: %3d%%  (%.0f KB/s)" % (min(pct, 100), (i + step) / 1024 / max(time.time() - t0, 0.1)))
        conn.send(tail)
        conn.sock.settimeout(120)  # checking the image and switching to it takes a moment
        r = conn.getresponse()
        answer = r.read().decode("utf-8", "replace")
    except Exception as e:
        die("the upload broke off (%s)" % e)
    if r.status == 401:
        die("wrong password - put the page's password (WEBPASS) in upload_flags: --auth=...")
    if r.status != 200:
        die("the robot said: %s" % answer)
    print("ota: %s  (%.0f s)" % (answer.strip(), time.time() - t0))


def main(argv):
    host, auth, path, espota = "ivy.local", "ivy12345", None, None
    for a in argv:
        if a.startswith("--host="):
            host = a[7:]
        elif a.startswith("--auth="):
            auth = a[7:]
        elif a.startswith("--espota="):
            espota = a[9:]
        elif a.startswith("--"):
            pass  # e.g. the old --port=3232: not needed any more
        else:
            path = a
    if not path:
        die("usage: ota_upload.py [--host=ivy.local] [--auth=password] firmware.bin")
    upload(host, auth, path, espota)


if __name__ == "__main__":
    main(sys.argv[1:])
else:
    Import("env")  # noqa: F821  (provided by PlatformIO)
    _espota = os.path.join(env.PioPlatform().get_package_dir("framework-arduinoespressif32") or "",  # noqa: F821
                           "tools", "espota.py")
    env.Replace(  # noqa: F821
        UPLOADCMD='"$PYTHONEXE" "%s" --host=$UPLOAD_PORT $UPLOAD_FLAGS "--espota=%s" "$SOURCE"'
        % (os.path.join(env.subst("$PROJECT_DIR"), "ota_upload.py"), _espota))  # noqa: F821
