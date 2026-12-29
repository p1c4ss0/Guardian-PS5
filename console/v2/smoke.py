"""Run the native Mac fixture from a temporary folder. Never connect to a PS5."""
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
    for run in range(3):
        adult = Path(folder, "adult")
        background = Path(folder, "background")
        if run==1:
            adult.touch()
        proc = subprocess.Popen([demo], cwd=folder, stdout=subprocess.PIPE, text=True)
        try:
            prefix = proc.stdout.readline().strip()
            assert len(prefix)==16, Path(folder,"test-v2.bin.startup").read_text()
            assert prefix in Path(folder,"test-v2.bin.startup").read_text()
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
            if run==2:
                request("status",status=503)
                print("Corrupt state refused")
                continue
            if not run:
                assert request("status")==0
                request("pair")
                code=proc.stdout.readline().strip()
                assert request("profiles",code)==[["Sky","River"],0]
                request("setup/0/0/330","012345",409)
                request("setup/0/1/330","012345")
                s=request("state")
                assert s["version"]=="2.0.0"
                assert s["childName"]=="River" and not s["enforce"] and s["allow"]=="0"*42
                assert s["names"][1]=='Example "Racing"'
                assert request(s["avatars"]["child"][1:])==icon
                request("avatar/adult",status=404)
                request("avatar/other",status=404)
                assert request("cover/"+str(s["names"].index("Game 0")))==large
                print("Alternate title, child avatar, missing adult avatar and large cover passed")
                allow="1"+"0"*40+"1"
                path=f'rules/{s["rev"]}/30/60/b{allow}/1'+"/-2"*7
                assert request(path)["enforce"]==1
                request(path,status=409)
                request("lock")
                request("state",status=403)
                request("avatar/child",status=403)
                request("cover/0",status=403)
                print("Pairing, role validation, approvals, stale revision and lock passed")
            else:
                assert request("status")==1
                request("state",status=403)
                request("login","012345")
                s=request("state")
                assert s["enforce"]==1 and s["allow"]==allow and s["wd"]==30 and s["zone"]==330
                (meta / "CUSA33333").mkdir()
                s=request("scan")
                assert s["allow"]==allow+"0"
                assert s["profile"]=="Adult"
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
        if run==1:
            Path(folder,"test-v2.bin").write_bytes(b"bad")
