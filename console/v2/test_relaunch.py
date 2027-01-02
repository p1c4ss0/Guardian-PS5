"""Exercise two native processes against an isolated simulated manager."""
import http.server
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

import test_220 as t

class Manager(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass
    def do_POST(self):
        assert self.path=="/api/v1/launch?slot=local/guardian"
        assert self.headers.get("X-PLDMGR-Request")=="1"
        calls.append(self.path)
        if len(calls)>1:
            children.append(subprocess.Popen([successor],cwd=t.folder,stdout=subprocess.PIPE,text=True))
        # Even HTTP success is not proof that a candidate booted.
        self.protocol_version="HTTP/1.1"
        self.send_response(200)
        self.end_headers()

def fixture():
    t.parent=t.Browser()
    t.start()
    t.parent.request("pair")
    t.parent.request("profiles",t.proc.stdout.readline().strip())
    t.parent.request("setup/0/1/0",t.PIN)
    state=t.parent.request("state")
    t.parent.request(f'rules/{state["rev"]}/60/60/b11/1'+"/-2"*7+"/0/1")
    time.sleep(2)
    before=t.parent.request("state")
    assert before["focus"]=="Foreground" and before["used"]>0
    t.parent.request("update/on",t.PIN)
    started=time.monotonic()
    t.parent.request("update/check")
    for _ in range(55):
        time.sleep(.1)
        if calls:
            break
    assert len(calls)==1 and time.monotonic()-started<6
    time.sleep(10)
    t.wait_for("rollback")
    assert installed.read_bytes()==b"old"
    assert not (t.folder/"test-v2.bin.handoff").exists()
    print("Foreground update started without waiting for Home. Missing successor restored old file and dashboard.")
    t.parent.request("update/check")
    assert t.proc.wait(timeout=25)==0 and len(children)==1
    # The actual candidate must have the same certificate and saved PIN.
    t.proc=children[0]
    t.parent.request("login",t.PIN)
    state=t.parent.request("state")
    assert state["autoUpdate"] and state["version"]=="2.3.1" and state["update"]=="updated"
    assert state["used"]>=before["used"] and state["allow"]==before["allow"]
    time.sleep(2)
    live=t.parent.request("state")
    assert live["focus"]=="Foreground" and live["used"]>state["used"]
    assert not (t.folder/"suspended").exists()
    assert installed.read_bytes()==candidate.read_bytes()
    assert installed.with_suffix(".elf.2.3.0.previous").read_bytes()==b"old"
    t.halt()
    print("New process took over, authenticated, and exited cleanly.")

if __name__=="__main__":
    calls,children=[],[]
    with tempfile.TemporaryDirectory() as tmp, http.server.HTTPServer(("127.0.0.1",0),Manager) as server:
        t.folder=Path(tmp)
        os.environ["GUARDIAN_TEST_MANAGER"]=str(server.server_port)
        threading.Thread(target=server.serve_forever,daemon=True).start()
        installed=t.folder/"payloads/local/guardian/Guardian.elf"
        installed.parent.mkdir(parents=True)
        installed.write_bytes(b"old")
        candidate=t.folder/"next"
        candidate.write_bytes(b"\x7fELF\x02\x01"+bytes(128))
        key=t.folder/"key.pem"
        pub=t.folder/"key.pub"
        subprocess.run(["openssl","genpkey","-algorithm","EC","-pkeyopt","ec_paramgen_curve:P-256","-out",key],check=True)
        subprocess.run(["openssl","pkey","-in",key,"-pubout","-out",pub],check=True)
        subprocess.run([sys.executable,"-B","console/v2/sign_update.py",installed,candidate,"2.3.1",key,t.folder/"fixture.bin"],check=True)
        subprocess.run([sys.executable,"-B","console/v2/build.py","--host"],check=True,
                       env=dict(os.environ,GUARDIAN_UPDATE_PUBLIC_KEY=str(pub)))
        # Recompile just the fixture entry point with the next build number.
        import shutil
        scratch=t.folder/"build"
        shutil.copytree(t.root/"console",scratch/"console",ignore=shutil.ignore_patterns("connect"))
        main=scratch/"console/v2/main.c"
        main.write_text(main.read_text().replace('GUARDIAN_BUILD 20300','GUARDIAN_BUILD 20301').replace('GUARDIAN_VERSION "2.3.0"','GUARDIAN_VERSION "2.3.1"'))
        (scratch/".build/v2").mkdir(parents=True)
        for name in ["v2/mbedtls.tgz","v2/sqlite.zip","v2/host"]:
            (scratch/".build"/name).symlink_to(t.root/".build"/name)
        original=t.folder/"original"
        shutil.copy2(t.demo,original)
        subprocess.run([sys.executable,"-B","console/v2/build.py","--host"],cwd=scratch,check=True,
                       env=dict(os.environ,GUARDIAN_UPDATE_PUBLIC_KEY=str(pub)))
        successor=scratch/".build/v2/demo"
        t.demo=original
        try:
            fixture()
        finally:
            server.shutdown()
            for proc in [t.proc,*children]:
                if proc.poll() is None:
                    proc.terminate()
                    proc.wait()
