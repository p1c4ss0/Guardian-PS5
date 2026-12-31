"""Build a generic console ELF without opening any household files."""
import hashlib
import json
import subprocess
import sys
import tarfile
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

def compile_unit(path):
    target = obj / (path.stem+".o")
    if not target.exists() or target.stat().st_mtime < max(x.stat().st_mtime for x in [path,src/"tls_config.h",src/"qr/qrcodegen.h",Path(__file__)]):
        subprocess.run(flags+["-c",str(path),"-o",str(target)],check=True)
    return str(target)

with ThreadPoolExecutor(5) as pool:
    objects = list(pool.map(compile_unit,sorted((tls/"library").glob("*.c"))))
# Vendored Project Nayuki QR Code generator 1.8.0 (MIT).
objects.append(compile_unit(src/"qr"/"qrcodegen.c"))
icon = Path("console/shield.png").read_bytes()
tile = (src/"tile/param.json").read_bytes()
meta = json.loads(tile)
if meta["titleId"]!="GDCN00001" or meta["deeplinkUri"]!="http://127.0.0.1:8765/guide" or meta["applicationCategoryType"]!=65536:
    sys.exit("Unexpected Guardian Connect shortcut")
page = Path("console/index.html").read_text().replace("<!-- onboarding -->",(src/"setup.html").read_text())
(obj/"assets.h").write_text("static const unsigned char tile_json[]={"+",".join(map(str,tile))+"};\nstatic const unsigned char shield_png[]={"+",".join(map(str,icon))+"};\nstatic const char page[]="+json.dumps(page,ensure_ascii=False)+";\n")
main = str(obj/"main.o")
subprocess.run(flags+["-I"+str(obj),"-Wall","-Wextra","-Werror","-c",str(src/"main.c"),"-o",main],check=True)
if host:
    subprocess.run(["clang","-Wl,-dead_strip",main,*objects,"-o",str(out/"demo")],check=True)
else:
    subprocess.run([".build/tools/ziglang/zig","ld.lld","-m","elf_x86_64","-pie","-T",str(sdk/"ldscripts/elf_x86_64.x"),
                    "--gc-sections","--eh-frame-hdr","-z","max-page-size=0x4000","--hash-style=gnu","-L",str(lib),
                    str(lib/"crt1.o"),main,*objects,"-lc","-lSceUserService","-lSceSystemService","-lSceAppInstUtil","-lkernel_web","-lSceLibcInternal","-lSceNet","-lSceRandom",
                    "-o",str(out/"Guardian.elf")],check=True)
