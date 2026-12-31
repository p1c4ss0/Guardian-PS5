"""Produce a signed stable upgrade tied to one exact, previously released ELF."""
import argparse
import hashlib
import re
from pathlib import Path
import struct
import subprocess

def build_id(version):
    if not re.fullmatch(r"[1-9][0-9]{0,3}(?:\.(?:0|[1-9][0-9]?)){2}",version):
        raise ValueError("Expected a canonical stable version")
    major,minor,patch=map(int,version.split("."))
    return major*10000+minor*100+patch

def message(previous, data, version):
    if not data.startswith(b"\x7fELF\2\1") or not 64 <= len(data) <= 4*1024*1024:
        raise ValueError("Expected a bounded 64-bit little endian ELF")
    return struct.pack("<8sII32s",b"GUARD01",build_id(version),len(data),
                       hashlib.sha256(previous).digest())+data

def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("previous", type=Path)
    cli.add_argument("new", type=Path)
    cli.add_argument("version", help="Stable major.minor.patch")
    cli.add_argument("private_key", type=Path)
    cli.add_argument("output", type=Path)
    args = cli.parse_args()
    try:
        payload = message(args.previous.read_bytes(),args.new.read_bytes(),args.version)
    except ValueError as exc:
        cli.error(str(exc))
    signature = subprocess.check_output(["openssl","dgst","-sha256","-sign",str(args.private_key)], input=payload)
    if not 64 <= len(signature) <= 80:
        cli.error("Use an ECDSA P-256 signing key")
    with args.output.open("xb") as output:
        output.write(payload + signature)

if __name__ == "__main__":
    main()
