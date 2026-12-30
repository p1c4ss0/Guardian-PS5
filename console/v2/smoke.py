"""Run the native Mac fixture from a temporary folder. Never connect to a PS5."""
import os
import base64
import hashlib
import http.client
import json
from pathlib import Path
import ssl
import subprocess
import struct
import tempfile
import time

demo = Path(".build/v2/demo").resolve()
with tempfile.TemporaryDirectory() as folder:
    meta = Path(folder, "appmeta")
    meta.mkdir()
    for i in range(40):
        title = meta / f"PPSA{i:05}"
        title.mkdir()
        (title / "param.json").write_text(json.dumps({"titleName":f"Game {i}"}))
    ps4 = Path(folder,"system-meta","CUSA22222")
    ps4.mkdir(parents=True)
    value = b'Example "Racing"\0'.ljust(128,b'\0')
    (ps4/"param.sfo").write_bytes(struct.pack("<4sIIIIHHIII",b"\0PSF",257,36,44,1,0,516,128,128,0)
                                  + b"TITLE\0\0\0" + value)
    avatar = Path(folder,"profile","0x00000016")
    avatar.mkdir(parents=True)
    icon = Path("console/shield.png").read_bytes()
    (avatar/"avatar.png").write_bytes(icon)
    large = icon.ljust(550000,b'\0')
    (meta/"PPSA00000"/"icon0.png").write_bytes(large)
    home=Path(folder,"home")
    home.touch()
    def check_tv(show, path="/connect"):
        for host,expected in [("other.invalid:8765",400),("127.0.0.1:8765",200 if show else 400),("127.0.0.1:8765",200 if show and path=="/guide" else 400)]:
            conn=http.client.HTTPConnection("127.0.0.1",8765,timeout=5)
            conn.request("GET",path,headers={"Host":host})
            res=conn.getresponse()
            data=res.read()
            assert res.status==expected and not res.getheader("Set-Cookie")
            if expected==200:
                assert base64.b64encode(icon) in data and b"Connect your phone" in data
                assert prefix.encode() in data and b"https://127.0.0.1:8765/" in data
                assert base64.b64encode(Path(folder,"guardian-connect.png").read_bytes()) in data
            else:
                assert not data
            conn.close()
    for run in range(7):
        adult = Path(folder, "adult")
        background = Path(folder, "background")
        if run in (1,3,4,5):
            adult.touch()
        if run in (1,2,4,5):
            home.touch()
        if run==6:
            Path(folder,"test-v2.bin").write_bytes(b"bad")
        if run==5:
            # Simulate the v2.0.0 record, with nonzero legacy padding.
            stored=Path(folder,"test-v2.bin")
            legacy=bytearray(stored.read_bytes())
            # The v2 digest precedes three trailing alignment bytes.
            assert len(legacy)==2992 and legacy[53:56]==b"GQR"
            assert legacy[2957:2989]==hashlib.sha256(legacy[:2957]).digest()
            legacy[52:56]=bytes([1,0,0,0])
            legacy[2957:2989]=hashlib.sha256(legacy[:2957]).digest()
            stored.write_bytes(legacy)
        env = dict(os.environ)
        if run==0:
            env["GUARDIAN_TEST_ABORT_ACCEPT"]="1"
        proc = subprocess.Popen([demo], cwd=folder, env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.PIPE if run==0 else None, text=True)
        try:
            prefix = proc.stdout.readline().strip()
            assert len(prefix)==16, Path(folder,"test-v2.bin.startup").read_text()
            assert prefix in Path(folder,"test-v2.bin.startup").read_text()
            assert Path(folder,"guardian-connect.png").read_bytes().startswith(b"\x89PNG")
            for method,path,host,expected in [
                ("GET","/","127.0.0.1:8765",302), ("HEAD","/","127.0.0.1:8765",302),
                ("GET","/","other.invalid:8765",400), ("GET","/state","127.0.0.1:8765",400),
                ("POST","/login","127.0.0.1:8765",400)]:
                plain=http.client.HTTPConnection("127.0.0.1",8765,timeout=5)
                plain.request(method,path,headers={"Host":host})
                result=plain.getresponse()
                assert result.status==expected and not result.read() and not result.getheader("Set-Cookie")
                assert result.getheader("Location")==("https://127.0.0.1:8765/" if expected==302 else None)
                plain.close()
            # Pin the public certificate from this isolated process, then
            # require normal certificate and IP validation on every request.
            pem=ssl.get_server_certificate(("127.0.0.1",8765),timeout=5)
            assert hashlib.sha256(ssl.PEM_cert_to_DER_cert(pem)).hexdigest().upper().startswith(prefix)
            ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
            ctx.load_verify_locations(cadata=pem)
            cookie = ""
            def request(path, pin="", status=200):
                global cookie
                conn = http.client.HTTPSConnection("127.0.0.1",8765,timeout=5,context=ctx)
                conn.connect()
                assert hashlib.sha256(conn.sock.getpeercert(True)).hexdigest().upper().startswith(prefix)
                headers={"X-Guardian":"v2","X-Pin":pin,"Cookie":cookie}
                image=path.startswith(("avatar/","cover/"))
                conn.request("GET" if image or path in ("state","status") else "POST","/"+path, headers=headers)
                res=conn.getresponse()
                body=res.read()
                if res.getheader("Set-Cookie"):
                    cookie=res.getheader("Set-Cookie").split(";")[0]
                assert res.status==status,(path,res.status,body[:80])
                conn.close()
                if status==200:
                    return body if image else json.loads(body)
            check_tv(run in (0,1))
            check_tv(run in (0,1,3,4,5), "/guide")
            home.unlink(missing_ok=True)
            if run==6:
                request("status",status=503)
                print("Corrupt state refused")
                continue
            if run in (2,3,4,5):
                request("login","012345")
                s=request("state")
                assert s["connect"]=={2:1,3:1,4:2,5:0}[run] and s["enforce"]==1
                assert s["allow"]==allow+"0" and s["wd"]==0
                if run==2:
                    request("stop","999999",403)
                    request("stop",status=403)
                    time.sleep(1.1)
                    used=request("state")["used"]
                    assert request("stop","012345")=={"stopping":True}
                    assert proc.wait(timeout=5)==0
                    assert "stopped 0" in Path(folder,"test-v2.bin.startup").read_text()
                    saved_ms=struct.unpack_from("<q",Path(folder,"test-v2.bin").read_bytes(),64)[0]
                    assert saved_ms>=used*1000 and saved_ms>0
                    print("Stop saved playtime and exited cleanly")
                if run==3:
                    assert s["used"]==saved_ms//1000
                    tmp=Path(folder,"test-v2.bin.tmp")
                    tmp.mkdir()
                    request("stop","012345",503)
                    tmp.rmdir()
                    assert request("status")==2 and request("state")["enforce"]==1
                    print("Restart restored saved time and rules. Failed stop kept dashboard available")
                    assert request(f'rules/{s["rev"]}/0/0/b{s["allow"]}/1'+"/-2"*7+"/2")["connect"]==2
                if run==5:
                    print("Child, active game, notifications only and paired legacy default skipped the TV page")
                continue
            if not run:
                assert request("status")==0
                request("pair")
                code=proc.stdout.readline().strip()
                assert request("profiles",code)==[["Sky","River"],0]
                request("setup/0/0/330","012345",409)
                request("setup/0/1/330","012345")
                s=request("state")
                assert s["version"]=="2.0.1" and s["connect"]==0
                assert s["childName"]=="River" and not s["enforce"] and s["allow"]=="0"*42
                assert s["names"][1]=='Example "Racing"'
                assert request(s["avatars"]["child"][1:])==icon
                request("avatar/adult",status=404)
                request("avatar/other",status=404)
                assert request("cover/"+str(s["names"].index("Game 0")))==large
                print("Alternate title, child avatar, missing adult avatar and large cover passed")
                allow="1"+"0"*40+"1"
                path=f'rules/{s["rev"]}/30/60/b{allow}/1'+"/-2"*7
                request(path+"/3",status=400)
                request(path+"/11",status=400)
                s=request(path+"/2")
                assert s["connect"]==2 and s["enforce"]==1
                s=request(f'rules/{s["rev"]}/30/60/b{allow}/1'+"/-2"*7+"/1")
                assert s["connect"]==1 and s["allow"]==allow
                request(path,status=409)
                request("lock")
                request("state",status=403)
                request("stop","012345",403)
                request("avatar/child",status=403)
                request("cover/0",status=403)
                print("Pairing, role validation, approvals, stale revision and lock passed")
            else:
                assert request("status")==1
                request("state",status=403)
                request("login","012345")
                s=request("state")
                assert s["connect"]==1 and s["enforce"]==1 and s["allow"]==allow and s["wd"]==30 and s["zone"]==330
                (meta / "CUSA33333").mkdir()
                s=request("scan")
                assert s["allow"]==allow+"0"
                assert s["profile"]=="Adult" and s["connect"]==1
                used=s["used"]
                assert request(f'rules/{s["rev"]}/0/0/b{s["allow"]}/1'+"/-2"*7)["limit"]==0
                time.sleep(2)
                assert request("state")["used"]==used
                other = Path(folder, "unmapped")
                other.touch()
                adult.unlink()
                time.sleep(2)
                s=request("state")
                assert s["profile"]=="Unmapped" and s["used"]==used
                assert not Path(folder,"suspended").exists()
                print("Unmapped profile excluded from accounting and suspension")
                background.touch()
                other.unlink()
                time.sleep(2)
                s=request("state")
                assert s["profile"]=="Child" and s["focus"]=="Background" and s["used"]==used
                assert not Path(folder,"suspended").exists()
                background.unlink()
                time.sleep(3)
                assert Path(folder,"suspended").exists()
                print("Adult and background excluded, foreground expiry simulated")
                request("lock")
                for i in range(5):
                    request("login","999999",403)
                request("login","012345",429)
                print("Restart persistence, discovery and PIN cooldown passed")
        finally:
            proc.terminate()
            proc.wait()
        if run==0:
            assert proc.stderr.read().splitlines()==["accept aborted"]
            print("Aborted accept recovered with the original listener")
