"""Isolated Mac integration tests. Only generated keys, profiles and local files."""
import hashlib
import http.client
import json
import os
from pathlib import Path
import sqlite3
import ssl
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[2]
demo = root / ".build/v2/demo"
PIN = "012345"

class Browser:
    cookie = ""
    def request(self, path, pin="", status=200, trust=False):
        context = ssl._create_unverified_context()
        conn = http.client.HTTPSConnection("127.0.0.1",8765,timeout=6,context=context)
        conn.connect()
        assert hashlib.sha256(conn.sock.getpeercert(True)).hexdigest().upper().startswith(prefix)
        headers={"Cookie":self.cookie,"X-Guardian":"v2","X-Pin":pin,"X-Remember":str(int(trust))}
        conn.request("GET" if path in ("state","status") or path.endswith("/state") else "POST","/"+path,headers=headers)
        r=conn.getresponse()
        data=r.read()
        conn.close()
        assert r.status==status,(path,r.status,data[:80])
        if r.getheader("Set-Cookie"):
            self.cookie=r.getheader("Set-Cookie").split(";")[0]
        if status==200:
            return json.loads(data)

def tv_check(start=False, status=200):
    conn=http.client.HTTPConnection("127.0.0.1",8765,timeout=6)
    conn.request("POST" if start else "GET","/guide/check" if start else "/guide/status",headers={"X-Guardian":"v2"})
    response=conn.getresponse()
    data=response.read().decode()
    conn.close()
    assert response.status==status and not response.getheader("Set-Cookie")
    return data

def wait_for(expected):
    for _ in range(60):
        state=parent.request("state")
        if state["update"]==expected:
            return state
        time.sleep(.1)
    raise AssertionError((expected,state["update"]))

def start():
    global proc,prefix
    proc=subprocess.Popen([demo],cwd=folder,env=dict(os.environ,GUARDIAN_TEST_UPDATE="1"),
                          stdout=subprocess.PIPE,text=True)
    prefix=proc.stdout.readline().strip()
    assert len(prefix)==16

def halt():
    parent.request("stop",PIN)
    assert proc.wait(timeout=6)==0

def check():
    parent.request("pair")
    parent.request("profiles",proc.stdout.readline().strip())
    tv_check(status=400)
    parent.request("setup/0/1/0",PIN)
    second.request("login",PIN,trust=True)
    stale=second.request("state")
    assert stale["allow"]=="00"
    path=f'rules/{stale["rev"]}/0/0/b21/1'+"/-2"*7+"/0/1"
    parent.request(path)
    second.request(path,status=409)
    assert second.request("state")["allow"]=="21"
    for title,kind in [("EMUL00001","Homebrew"),("PLAYD1234","Playden"),("VIDE00001","Video"),("NPXS00001","System"),("GDCN00001","Guide")]:
        app=folder/"apps"/title
        app.mkdir(parents=True,exist_ok=True)
        (app/"eboot.bin").write_bytes(b"test")
        meta=folder/"appmeta"/title
        meta.mkdir(parents=True,exist_ok=True)
        (meta/"param.json").write_text(json.dumps(dict(titleName=kind,applicationCategoryType=65536 if kind=="Video" else 0)))
    s=parent.request("scan")
    assert s["allow"]=="21111" and s["defaultRule"]==1
    assert sorted(s["categories"])==list("01223")
    time.sleep(3)
    assert second.request("state")["used"]==s["used"] and not (folder/"suspended").exists()
    emu=folder/"emulator"
    emu.touch()
    time.sleep(3)
    timed=parent.request("state")
    assert timed["game"]=="Homebrew" and timed["used"]>s["used"] and (folder/"suspended").exists()
    emu.unlink()
    print("Timed emulator counted at expiry with simulated suspension")
    parent.request("lock")
    parent.request("state",status=403)
    second.request("state")
    parent.request("login",PIN)
    halt()
    start()
    assert second.request("state")["defaultRule"]==1
    parent.request("login",PIN)
    parent.request("revoke","000000",403)
    second.request("state")
    parent.request("revoke",PIN)
    second.request("state",status=403)
    print("Per-app rules, system exclusions, untimed at zero, stale saves, simultaneous access and trust across restart passed")
    (folder/"catalog").mkdir()
    (folder/"missing").mkdir()
    for title,base,category in [("LINK00001","apps/LINK00001/sce_sys",66048),
                                ("LINK00002","appmeta/LINK00002",65536),
                                ("PPSA43210","appmeta/PPSA43210",0)]:
        (folder/"catalog"/title).touch()
        directory=folder/base
        directory.mkdir(parents=True)
        record=dict(titleName="BlackBox" if not category else title,applicationCategoryType=category)
        if category:
            record.update(deeplinkUri="https://example.invalid")
        (directory/"param.json").write_text(json.dumps(record))
    db=sqlite3.connect(folder/"app.db")
    for user in (11,22,33):
        table=f"tbl_iconinfo_{user:010d}"
        db.execute(f"CREATE TABLE {table}(titleId TEXT PRIMARY KEY,visible INTEGER)")
        db.executemany(f"INSERT INTO {table} VALUES (?,?)",
                       [("PPSA43210",1),("LINK00001",1),("LINK00002",int(user==11))])
    db.commit()
    def flags(user):
        return dict(db.execute(f"SELECT * FROM tbl_iconinfo_{user:010d}"))
    apps=parent.request("scan")
    assert apps["categories"].count("5")==2
    assert apps["categories"][apps["names"].index("BlackBox")]=="2"
    idx=apps["names"].index("LINK00001")
    app=apps["names"].index("BlackBox")
    assert apps["hiddenIcons"][app]=="0"
    target=f'child/0/icon/{apps["rev"]}/22/{app}/'
    parent.request(target.removeprefix("child/0/")+"1",PIN,400)
    parent.request(target+"1","000000",403)
    parent.request(target.replace("/22/","/11/")+"1",PIN,409)
    parent.request(target+"1",PIN)
    parent.request(target+"1",PIN,409)
    assert parent.request("state")["hiddenIcons"][app]=="1"
    assert flags(11)["PPSA43210"]==flags(33)["PPSA43210"]==1 and flags(22)["PPSA43210"]==0
    # A console catalog rebuild can make a saved icon visible again.
    # Reset a game and shortcut, then cancel only the pending shortcut.
    link=f'child/0/icon/{apps["rev"]}/22/{idx}/'
    parent.request(link+"1",PIN)
    with db:
        db.execute("UPDATE tbl_iconinfo_0000000022 SET visible=1 WHERE titleId IN ('PPSA43210','LINK00001')")
    pending=parent.request("state")
    assert pending["hiddenIcons"][app]==pending["hiddenIcons"][idx]=="p"
    parent.request(link+"0","000000",403)
    parent.request(link+"0",PIN)
    assert parent.request("state")["hiddenIcons"][idx]=="0"
    time.sleep(12)
    assert flags(22)["PPSA43210"]==1  # foreground play defers repair
    (folder/"home").touch()
    db.execute("BEGIN IMMEDIATE")
    time.sleep(12)
    assert flags(22)["PPSA43210"]==1
    db.rollback()
    for _ in range(70):
        if flags(22)["PPSA43210"]==0: break
        time.sleep(.2)
    assert flags(22)=={"PPSA43210":0,"LINK00001":1,"LINK00002":0}
    assert flags(11)["PPSA43210"]==flags(33)["PPSA43210"]==1
    repaired=parent.request("state")
    assert repaired["hiddenIcons"][app]=="1" and repaired["allow"]==apps["allow"]
    (folder/"home").unlink()
    print("Pending hides, cancellation, foreground deferral, lock retry and profile isolation passed")
    parent.request(target+"0",PIN)
    assert flags(22)["PPSA43210"]==1 and flags(22)["LINK00002"]==0
    modes=list(apps["allow"])
    modes[idx]="2"
    locked=parent.request(f'rules/{apps["rev"]}/0/0/b{"".join(modes)}/1'+"/-2"*7+"/0/1")
    assert locked["allow"]==apps["allow"]
    (folder/"catalog/PPSA43210").unlink()
    (folder/"missing/PPSA43210").touch()
    gone=parent.request("scan")
    assert gone["categories"][apps["names"].index("BlackBox")]=="6"
    # A warm scan still has the old display name. Restart without the app
    # to exercise the empty name cache and the first parent dashboard read.
    halt()
    start()
    parent.request("login",PIN)
    cold=parent.request("child/0/state")
    assert cold["categories"]==gone["categories"] and cold["allow"]==gone["allow"]
    assert len(cold["names"])==len(cold["allow"]) and cold["names"][app]=="PPSA43210"
    print("First dashboard read after restart with a missing app passed")
    # The startup Media check briefly owns the catalog. Wait for it to
    # finish before requesting a new scan, without delaying the first read.
    for _ in range(50):
        if parent.request("state")["tile"] not in ("waiting","installing"):
            break
        time.sleep(.1)
    else:
        raise AssertionError("Startup catalog check did not finish")
    (folder/"missing/PPSA43210").unlink()
    (folder/"catalog/PPSA43210").touch()
    restored=parent.request("scan")
    assert restored["categories"]==apps["categories"] and restored["allow"]==apps["allow"]
    print("Registered shortcuts without executables, category hints, read-only rules and reinstall passed")
    third=folder/"third"
    third.touch()
    sibling=parent.request(f'child/0/add/{restored["rev"]}/33')
    (folder/"adult").touch()
    time.sleep(1.5)
    target=f'child/1/icon/{sibling["rev"]}/33/{idx}/1'
    parent.request(target,PIN)
    assert flags(33)["LINK00001"]==0 and flags(22)["LINK00001"]==1
    remove=f'child/1/remove/{sibling["rev"]}/33'
    db.execute("BEGIN IMMEDIATE")
    parent.request(remove,PIN,503)
    db.rollback()
    assert flags(33)["LINK00001"]==0
    parent.request(remove,PIN)
    assert flags(33)["LINK00001"]==1 and flags(33)["LINK00002"]==0
    db.close()
    print("Profile isolation, PIN, show, locked database and selective restoration passed")
    parent.request("login",PIN)
    rev=parent.request("state")["rev"]
    sibling=parent.request(f'child/0/add/{rev}/33')
    third.unlink()
    absent=parent.request("child/1/state")
    assert absent["slot"]==0 and absent["children"][-1][3]
    forget=f'child/1/forget/{sibling["rev"]}/33'
    third.touch()
    parent.request(forget,PIN,409)
    third.unlink()
    parent.request(forget,PIN)
    parent.request("login",PIN)
    assert parent.request("state")["allow"]==restored["allow"]
    print("Absent sibling retained, reappearance protected, PIN cleanup preserved remaining rules")
    install=folder/"payloads/local/Guardian/Guardian.elf"
    install.parent.mkdir(parents=True)
    install.write_bytes(b"previous")
    new=folder/"new"
    new.write_bytes(b"\x7fELF\x02\x01"+bytes(128))
    bundle=folder/"fixture.bin"
    def sign(version):
        bundle.unlink(missing_ok=True)
        subprocess.run([sys.executable,root/"console/v2/sign_update.py",install,new,version,key,bundle],check=True)
    sign("2.1.0")
    parent.request("update/check")
    wait_for("invalid")
    sign("2.3.3")
    signed=bundle.read_bytes()
    bundle.write_bytes(signed[:-1]+bytes([signed[-1]^1]))
    parent.request("update/check")
    wait_for("invalid")
    bundle.write_bytes(signed)
    assert tv_check(True)=="Checking…"
    wait_for("ready")
    assert "v2.3.3 verified" in tv_check()
    parent.request("update/apply","000000",403)
    install.write_bytes(b"unknown")
    parent.request("update/apply",PIN)
    wait_for("manual")
    assert install.read_bytes()==b"unknown"
    install.write_bytes(b"previous")
    duplicate=folder/"payloads/Other/Guardian.elf"
    duplicate.parent.mkdir()
    duplicate.write_bytes(b"previous")
    parent.request("update/check")
    wait_for("ready")
    parent.request("update/apply",PIN)
    wait_for("manual")
    assert install.read_bytes()==duplicate.read_bytes()==b"previous"
    duplicate.unlink()
    parent.request("update/check")
    wait_for("ready")
    parent.request("update/apply",PIN)
    wait_for("staged")
    assert "v2.3.3 saved" in tv_check()
    assert install.read_bytes()==new.read_bytes()
    install.with_suffix(".elf.2.3.2.previous").replace(install)
    flat=folder/"payloads/Other/Guardian.elf"
    install.replace(flat)
    install=flat
    parent.request("update/on",PIN)
    halt()
    start()
    second.request("state",status=403)
    parent.request("login",PIN)
    assert parent.request("state")["autoUpdate"]
    parent.request("update/check")
    wait_for("staged")
    assert "v2.3.3 saved" in tv_check()
    assert install.read_bytes()==new.read_bytes()
    assert install.with_suffix(".elf.2.3.2.previous").read_bytes()==b"previous"
    parent.request("update/off",PIN)
    assert parent.request("state")["allow"]==restored["allow"]
    halt()
    print("Bad signatures, downgrade, PIN gates, unknown copy, opt-in persistence, backup and next-launch replacement passed")

if __name__=="__main__":
    with tempfile.TemporaryDirectory() as tmp:
        folder=Path(tmp)
        key=folder/"fixture.pem"
        public=folder/"public.pem"
        subprocess.run(["openssl","genpkey","-algorithm","EC","-pkeyopt","ec_paramgen_curve:P-256","-out",key],check=True)
        subprocess.run(["openssl","pkey","-in",key,"-pubout","-out",public],check=True)
        subprocess.run([sys.executable,"console/v2/build.py","--host"],cwd=root,check=True,
                       env=dict(os.environ,GUARDIAN_UPDATE_PUBLIC_KEY=str(public)))
        parent,second=Browser(),Browser()
        start()
        try:
            check()
        finally:
            if proc.poll() is None:
                proc.terminate()
                proc.wait()
