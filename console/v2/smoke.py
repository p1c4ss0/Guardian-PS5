"""Run the native Mac fixture from a temporary folder. Never connect to a PS5."""
import os
import base64
import hashlib
import http.client
import json
from pathlib import Path
import ssl
import socket
import subprocess
import struct
import tempfile
import time

demo = Path(".build/v2/demo").resolve()
expected_version = "2.2.2"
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
                assert f"<span class='version'>v{expected_version}</span>".encode() in data
                assert b"/guide/status" in data and b"Checking. Confirm" not in data
                assert prefix.encode() in data and b"https://127.0.0.1:8765/" in data
                assert base64.b64encode(Path(folder,"guardian-connect.png").read_bytes()) in data
            else:
                assert not data
            conn.close()
    tile=Path(folder,'apps','GDCN00001')
    # Run the blocked scan before allowing a clean installation.
    foreign_app=tile.parent/"TEST00001"
    for run in (0,1,2,3,9,4,10,11,5,6,7,8):
        adult = Path(folder, "adult")
        background = Path(folder, "background")
        if run in (1,3,4,5,6,7,9):
            adult.touch()
        if run in (1,2,4,5,6,7,9):
            home.touch()
        if run==8:
            # Simulate a torn multi-child write ending on an exact v2.0 boundary.
            stored=Path(folder,"test-v2.bin")
            stored.write_bytes(multi[:2992])
        if run==4:
            adult.unlink()
            home.unlink(missing_ok=True)
        if run==10:
            (tile/"eboot.bin").unlink()  # PS5Upload shortcut after reboot
        if run==11:
            Path(folder,"tile.registered").unlink()
        if run==5:
            Path(folder,"tile.registered").touch()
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
        if run in (10,11): env["GUARDIAN_TILE_READONLY"]="1"
        if run in (0,1,2): env["GUARDIAN_TILE_NOAPI"]="1"
        if run in (4,9): env["GUARDIAN_TILE_SCAN"]="1"
        if run==4: env["GUARDIAN_TILE_SLOW"]="1"
        if run==9: foreign_app.mkdir(parents=True)
        if run in (3,5): env["GUARDIAN_TILE_FAIL"]="1"
        if run==6: (tile/"sce_sys/icon0.png").write_bytes(b"foreign")
        if run==0:
            env["GUARDIAN_TEST_ABORT_ACCEPT"]="1"
        proc = subprocess.Popen([demo], cwd=folder, env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.PIPE if run==0 else None, text=True)
        try:
            prefix = proc.stdout.readline().strip()
            if run: assert original_prefix==prefix
            original_prefix=prefix
            assert len(prefix)==16, Path(folder,"test-v2.bin.startup").read_text()
            assert prefix in Path(folder,"test-v2.bin.startup").read_text()
            assert Path(folder,"guardian-connect.png").read_bytes().startswith(b"\x89PNG")
            for method,path,host,expected in [
                ("GET","/","guardian.local:8765",302), ("GET","/","127.0.0.1:8765",302), ("HEAD","/","127.0.0.1:8765",302),
                ("GET","/","other.invalid:8765",400), ("GET","/state","127.0.0.1:8765",400),
                ("POST","/login","127.0.0.1:8765",400)]:
                plain=http.client.HTTPConnection("127.0.0.1",8765,timeout=5)
                plain.request(method,path,headers={"Host":host})
                result=plain.getresponse()
                assert result.status==expected and not result.read() and not result.getheader("Set-Cookie")
                assert result.getheader("Location")==("https://"+host+"/" if expected==302 else None)
                plain.close()
            # Pin the public certificate from this isolated process, then
            # require normal certificate and IP validation on every request.
            pem=ssl.get_server_certificate(("127.0.0.1",8765),timeout=5)
            assert hashlib.sha256(ssl.PEM_cert_to_DER_cert(pem)).hexdigest().upper().startswith(prefix)
            ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
            ctx.load_verify_locations(cadata=pem)
            with socket.create_connection(("127.0.0.1",8765),timeout=5) as sock:
                with ctx.wrap_socket(sock,server_hostname="guardian.local") as secure:
                    secure.sendall(b"GET / HTTP/1.1\r\nHost: guardian.local:8765\r\n\r\n")
                    assert secure.recv(128).startswith(b"HTTP/1.1 200")
            assert Path(folder,"test-v2.bin.tls").stat().st_mode & 0o077 == 0
            cookie = ""
            def request(path, pin="", status=200):
                global cookie
                conn = http.client.HTTPSConnection("127.0.0.1",8765,timeout=5,context=ctx)
                conn.connect()
                assert hashlib.sha256(conn.sock.getpeercert(True)).hexdigest().upper().startswith(prefix)
                headers={"X-Guardian":"v2","X-Pin":pin,"Cookie":cookie}
                image=path.startswith(("avatar/","cover/"))
                conn.request("GET" if image or path.endswith("/state") or path in ("state","status") else "POST","/"+path, headers=headers)
                res=conn.getresponse()
                body=res.read()
                if res.getheader("Set-Cookie"):
                    cookie=res.getheader("Set-Cookie").split(";")[0]
                assert res.status==status,(path,res.status,body[:80])
                conn.close()
                if status==200:
                    return body if image else json.loads(body)
            def settled():
                for _ in range(40):
                    state=request("state")
                    if state["tile"] not in ("waiting","installing"): return state
                    time.sleep(0.1)
                raise AssertionError("Installer did not finish")
            if run in (10,11):
                request("login","012345")
                status=settled()
                assert status["profile"]=="Child" and status["focus"]=="Foreground"
                assert status["tile"]==("installed" if run==10 else "present"),status["tile"]
                assert not (tile/"eboot.bin").exists()
                assert (tile/"sce_sys/param.json").stat().st_mtime_ns==installed_at
                check_tv(False,"/guide")
                print("Child in game, read-only recognition:",status["tile"])
                continue
            if run==9:
                request("login","012345")
                status=settled()
                assert status["tile"]=="blocked",(status["tile"],status["profile"],status["focus"],list(tile.parent.iterdir()))
                assert not tile.exists() and not Path(folder,"tile.registered").exists()
                foreign_app.rmdir()
                print("Unregistered sibling app blocked library scan before staging")
                continue
            if run==4:
                request("login","012345")
                assert Path(folder,"tile.started").exists()
                playing=request("state")
                assert playing["tile"]=="installing" and playing["profile"]=="Child" and playing["focus"]=="Foreground"
                check_tv(False,"/guide")
                time.sleep(2.2)
                assert request("state")["used"]>playing["used"]
                Path(folder,"tile.release").touch()
                assert settled()["tile"]=="installed"
                print("Accounting and dashboard continued through slow registration during child gameplay")
            if run<4 and run!=3: assert not tile.exists()
            if run==4:
                assert (tile/"eboot.bin").read_bytes()==b"Guardian Connect opens the local guide in the console browser.\n"
            if run in (4,5):
                assert (tile/"sce_sys/icon0.png").read_bytes()==icon
                assert (tile/"sce_sys/param.json").read_bytes()==Path("console/v2/tile/param.json").read_bytes()
            if run==6:
                assert (tile/"sce_sys/icon0.png").read_bytes()==b"foreign"
            check_tv(run in (0,1))
            check_tv(run in (0,1,3,5,6,7), "/guide")
            home.unlink(missing_ok=True)
            if run==8:
                request("status",status=503)
                print("Corrupt state refused")
                continue
            if run==7:
                request("login","012345")
                restored=request("state")
                assert restored["childName"]=="Lake" and restored["used"]==kept["used"]
                assert restored["bonus"]==15 and restored["wd"]==25
                request(f'child/0/bonus/{original["rev"]}/15',status=409)
                print("Single remaining child restored after restart, stale grant refused")
                continue
            if run==6:
                request("login","012345")
                original=settled()
                assert original["tile"]=="conflict"
                sibling=request("child/1/state")
                assert original["wd"]==0 and original["bonus"]==0 and original["enforce"]
                assert sibling["wd"]==25 and sibling["bonus"]==15 and not sibling["enforce"]
                assert sibling["used"]>=1 and original["used"]==initial
                print("Independent rules, extra time and accounting survived restart")
                stored=Path(folder,"test-v2.bin")
                multi=stored.read_bytes()
                remove=f'child/0/remove/{original["rev"]}/22'
                request(remove,"999999",403)
                request("child/0/remove/0/22","012345",409)
                request(f'child/0/remove/{original["rev"]}/33',"012345",409)
                tmp=Path(folder,"test-v2.bin.tmp")
                tmp.mkdir()
                request(remove,"012345",503)
                tmp.rmdir()
                assert stored.read_bytes()==multi and request("child/1/state")["bonus"]==15
                assert request(remove,"012345")=={"removed":True}
                request("state",status=403)
                request("login","012345")
                kept=request("state")
                assert len(stored.read_bytes())==2992 and kept["childName"]=="Lake"
                for k in ("used","bonus","allow","enforce","days","wd","we","connect"):
                    assert kept[k]==sibling[k],k
                request(f'child/0/remove/{kept["rev"]}/33',"012345",409)
                print("Removal guarded, failed save rolled back, sibling retained and last child protected")
                continue
            if run in (2,3,4,5):
                if run!=4: request("login","012345")
                s=settled()
                if run==3:
                    assert s["profile"]=="Adult" and s["focus"]=="Foreground"
                    assert not tile.exists() and s["tileCode"]=="00000001"
                assert s["tile"]=={2:"unavailable",3:"rejected",4:"installed",5:"installed"}[run], (run,s["tile"])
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
                if run==4:
                    installed_at=(tile/"sce_sys/param.json").stat().st_mtime_ns
                    assert Path(folder,"tile.registered").exists()
                if run==5:
                    assert (tile/"sce_sys/param.json").stat().st_mtime_ns==installed_at
                    assert not (tile/"eboot.bin").exists()
                    assert s["tileCode"]=="00000000"
                    print("Clean scan installed the shortcut, restart preserved existing files")
                    Path(folder,"third").touch()
                    initial=s["used"]
                    request(f'child/0/add/{s["rev"]}/11',status=409)
                    request(f'child/0/add/{s["rev"]}/22',status=409)
                    added=request(f'child/0/add/{s["rev"]}/33')
                    assert added["slot"]==1 and added["childName"]=="Lake"
                    assert not added["enforce"] and added["used"]==0 and "1" not in added["allow"]
                    sibling=request(f'child/1/rules/{added["rev"]}/25/25/b{added["allow"]}/0'+"/-2"*7)
                    sibling=request(f'child/1/bonus/{sibling["rev"]}/15')
                    assert sibling["bonus"]==15
                    adult.unlink()
                    Path(folder,"second").touch()
                    time.sleep(3.2)
                    assert request("child/1/state")["used"]>=1
                    assert request("child/0/state")["profile"]=="Other child"
                    assert request("child/0/state")["used"]==initial
                    assert request("stop","012345")=={"stopping":True}
                    assert proc.wait(timeout=5)==0
                    Path(folder,"second").unlink()
                continue
            if not run:
                assert request("status")==0
                request("pair")
                code=proc.stdout.readline().strip()
                assert request("profiles",code)==[["Sky","River"],0]
                request("setup/0/0/330","012345",409)
                request("setup/0/1/330","012345")
                s=request("state")
                assert s["tile"] in ("waiting","installing","unavailable")
                assert s["version"]==expected_version and s["connect"]==0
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
                s=settled()
                assert s["tile"]=="unavailable"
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
