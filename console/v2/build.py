"""Build a generic console ELF without opening any household files."""
import os
import re
import hashlib
import json
import subprocess
import sys
import tarfile
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

out = Path(".build/v2")
out.mkdir(parents=True, exist_ok=True)
archive = out / "mbedtls.tgz"
tls = out / "mbedtls-3.6.8"
if not archive.exists():
    subprocess.run(["curl", "-fsSL", "https://codeload.github.com/Mbed-TLS/mbedtls/tar.gz/refs/tags/v3.6.8", "-o", archive], check=True)
if hashlib.sha256(archive.read_bytes()).hexdigest() != "c598679966bb634caa89714fb1b67dc355e99514457f989e0770fd79d2939474":
    sys.exit("Unexpected Mbed TLS archive")
if not tls.exists():
    with tarfile.open(archive) as package:
        package.extractall(out, filter="data")
src = Path("console/v2")
host = "--host" in sys.argv
production = "--production" in sys.argv
if production:
    if host or os.getenv("GUARDIAN_UPDATE_PUBLIC_KEY"):
        sys.exit("Production requires the console build and reviewed public key")
    code = (src/"main.c").read_text()
    version = re.search(r'^#define GUARDIAN_VERSION "([^"]+)"$',code,re.M)[1]
    build = int(re.search(r'^#define GUARDIAN_BUILD ([0-9]+)$',code,re.M)[1])
    from sign_update import build_id
    if "-" in version:
        sys.exit("Production requires a stable version")
    if build != build_id(version):
        sys.exit("Inconsistent production build number")
    if not (src/"production.pub").is_file():
        sys.exit("Missing reviewed production public key")
obj = out / ("host" if host else "ps5")
obj.mkdir(exist_ok=True)
sdk = Path(".build/fw1442/ps5-payload-sdk").resolve()
lib = sdk / "target/lib"
flags = ["clang", "-Os", "-fPIC", "-ffunction-sections", "-fdata-sections",
         "-I"+str(tls/"include"), "-I"+str(src), "-I"+str(out), "-Iconsole",
         '-DMBEDTLS_CONFIG_FILE="tls_config.h"']
if not host:
    if hashlib.sha256((lib/"crt1.o").read_bytes()).hexdigest() != "02bf9b020926914a4d2d2450aca0dc5c616a577cd38f97efaa30159f1b1232d2":
        sys.exit("Expected the verified 14.42 SDK runtime")
    flags += ["-target","x86_64-sie-ps5","-fvisibility-nodllstorageclass=default","-isysroot",str(sdk),
              "-isystem",str(sdk/"target/include"),"-fno-stack-protector","-fno-plt","-femulated-tls"]

# SQLite's public-domain amalgamation, pinned for both host and console.
sqlzip = out / "sqlite.zip"
if not sqlzip.exists():
    subprocess.run(["curl","-fsSL","https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip","-o",sqlzip],check=True)
if hashlib.sha256(sqlzip.read_bytes()).hexdigest() != "1d3049dd0f830a025a53105fc79fd2ab9431aea99e137809d064d8ee8356b032":
    sys.exit("Unexpected SQLite archive")
sql = out / "sqlite-amalgamation-3500400"
with zipfile.ZipFile(sqlzip) as package:
    for file in ("sqlite3.c","sqlite3.h"):
        data = package.read(sql.name+"/"+file)
        if not (sql/file).exists() or (sql/file).read_bytes()!=data:
            package.extract(sql.name+"/"+file,out)
flags += ["-I"+str(sql),"-DSQLITE_THREADSAFE=0","-DSQLITE_TEMP_STORE=2",
          "-DSQLITE_OMIT_LOAD_EXTENSION","-DSQLITE_DQS=0","-DSQLITE_OMIT_JSON",
          "-DSQLITE_OMIT_DEPRECATED","-DSQLITE_UNTESTABLE"]

def compile_unit(path):
    target = obj / (path.stem+".o")
    if not target.exists() or target.stat().st_mtime < max(x.stat().st_mtime for x in [path,src/"tls_config.h",src/"qr/qrcodegen.h",Path(__file__)]):
        subprocess.run(flags+["-c",str(path),"-o",str(target)],check=True)
    return str(target)

with ThreadPoolExecutor(5) as pool:
    objects = list(pool.map(compile_unit,sorted((tls/"library").glob("*.c"))))
objects.append(compile_unit(sql/"sqlite3.c"))
# Vendored Project Nayuki QR Code generator 1.8.0 (MIT).
objects.append(compile_unit(src/"qr"/"qrcodegen.c"))
icon = Path("console/shield.png").read_bytes()
tile = (src/"tile/param.json").read_bytes()
meta = json.loads(tile)
if meta["titleId"]!="GDCN00001" or meta["deeplinkUri"]!="http://127.0.0.1:8765/guide" or meta["applicationCategoryType"]!=65536:
    sys.exit("Unexpected Guardian Connect shortcut")
page = Path("console/index.html").read_text().replace("<!-- onboarding -->",(src/"setup.html").read_text())
(obj/"assets.h").write_text("static const unsigned char tile_json[]={"+",".join(map(str,tile))+"};\nstatic const unsigned char shield_png[]={"+",".join(map(str,icon))+"};\nstatic const char page[]="+json.dumps(page,ensure_ascii=False)+";\n")
with (obj/"assets.h").open("a") as f:
    f.write("static const char child_page[]="+json.dumps((src/"playtime.html").read_text(),ensure_ascii=False)+";\n")
# Only public material goes in the executable. Without a pinned release
# key the updater is unavailable, including on the loopback guide.
public = src/"production.pub" if production else os.getenv("GUARDIAN_UPDATE_PUBLIC_KEY")
pem = Path(public).read_text().strip()+"\n" if public else ""
if pem and not re.fullmatch(r"-----BEGIN PUBLIC KEY-----\n[A-Za-z0-9+/=\n]+-----END PUBLIC KEY-----\n",pem):
    sys.exit("Expected one PEM public key")
if public:
    check = subprocess.check_output(["openssl","pkey","-pubin","-text","-noout"],input=pem.encode())
    if b"ASN1 OID: prime256v1" not in check:
        sys.exit("Expected P-256 signing public key")
roots = ""
if public:
    ca = Path(os.getenv("GUARDIAN_CA_FILE","/etc/ssl/cert.pem")).read_text()
    roots = "".join(re.findall(r"-----BEGIN CERTIFICATE-----[^-]+-----END CERTIFICATE-----",ca)).replace("-----END CERTIFICATE-----","-----END CERTIFICATE-----\n")
    if not roots:
        sys.exit("No HTTPS trust roots")
with (obj/"assets.h").open("a") as f:
    for name,value in (("update_key",pem),("update_roots",roots)):
        f.write("static const unsigned char "+name+"[]="+json.dumps(value)+";\n")
main = str(obj/"main.o")
subprocess.run(flags+["-I"+str(obj),"-Wall","-Wextra","-Werror","-c",str(src/"main.c"),"-o",main],check=True)
if host:
    subprocess.run(["clang","-Wl,-dead_strip",main,*objects,"-o",str(out/"demo")],check=True)
else:
    subprocess.run([".build/tools/ziglang/zig","ld.lld","-m","elf_x86_64","-pie","-T",str(sdk/"ldscripts/elf_x86_64.x"),
                    "--gc-sections","--eh-frame-hdr","-z","max-page-size=0x4000","--hash-style=gnu","-L",str(lib),
                    str(lib/"crt1.o"),main,*objects,"-lc","-lSceUserService","-lSceSystemService","-lSceAppInstUtil","-lkernel_web","-lSceLibcInternal","-lSceNet","-lSceRandom",
                    "-o",str(out/"Guardian.elf")],check=True)
