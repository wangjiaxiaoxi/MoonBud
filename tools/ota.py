"""Build detached signed OTA assets from a verified application, never a merged BIN."""
import argparse, ctypes as ct, hashlib, re, struct, subprocess, sys
from pathlib import Path
from cryptography.hazmat.primitives import hashes, serialization as ser
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.exceptions import InvalidSignature

root = Path(__file__).resolve().parents[1]
keyfile = root / ".local/moonbud-ota-v1.dpapi"
public = root / "main/ota_public.h"
class Blob(ct.Structure):
    _fields_ = [("size", ct.c_uint32), ("data", ct.c_void_p)]

def protected(raw, encrypt):
    # Windows DPAPI, current account only. No key on the command line.
    buf = ct.create_string_buffer(raw)
    src, dst = Blob(len(raw), ct.addressof(buf)), Blob()
    lib = ct.windll.crypt32
    op = lib.CryptProtectData if encrypt else lib.CryptUnprotectData
    if not op(ct.byref(src), None, None, None, None, 1, ct.byref(dst)):
        raise ct.WinError()
    try:
        return ct.string_at(dst.data, dst.size)
    finally:
        ct.memset(dst.data, 0, dst.size)
        ct.windll.kernel32.LocalFree(ct.c_void_p(dst.data))

def header(key):
    der = key.public_key().public_bytes(ser.Encoding.DER, ser.PublicFormat.SubjectPublicKeyInfo)
    return "static const unsigned char ota_pub[]={" + ",".join(map(str,der)) + "};\n"

def init():
    if public.exists() or keyfile.exists():
        raise SystemExit("Existing trust root. Refusing to replace it.")
    if subprocess.call(["git","check-ignore","-q",str(keyfile)],cwd=root):
        raise SystemExit("Key directory must be ignored")
    key = ec.generate_private_key(ec.SECP256R1())
    keyfile.parent.mkdir(exist_ok=True)
    with keyfile.open("xb") as f:
        f.write(protected(key.private_bytes(ser.Encoding.DER, ser.PrivateFormat.PKCS8, ser.NoEncryption()), True))
    public.write_text(header(key), encoding="ascii")
    print("Created protected signing key and public verification header")

def package(community):
    subprocess.run([sys.executable,str(root/"tools/validate.py")] + (["--community"] if community else []),check=True)
    folder = root / (".sdk/hubbuild" if community else "build")
    app = (folder/"moonbud.bin").read_bytes()
    version = app[48:80].split(b"\0")[0].decode("ascii")
    channel = "-community" if community else ""
    base = version.removesuffix(channel)
    if not re.fullmatch(r"(0|[1-9][0-9]{0,3})(\.(0|[1-9][0-9]{0,3})){2}",base) or version!=base+channel:
        raise ValueError("Bad release channel")
    key = ser.load_der_private_key(protected(keyfile.read_bytes(),False),None)
    if header(key)!=public.read_text(encoding="ascii") or key.public_key().public_bytes(ser.Encoding.DER,ser.PublicFormat.SubjectPublicKeyInfo) not in app:
        raise ValueError("This application does not trust the local key")
    meta = struct.pack("<8sB3HI32s",b"MB216AB1",int(community),*map(int,base.split(".")),len(app),hashlib.sha256(app).digest())
    algo = ec.ECDSA(hashes.SHA256())
    signature = key.sign(meta,algo)
    key.public_key().verify(signature,meta,algo)
    try:
        key.public_key().verify(signature,meta[:-1]+bytes([meta[-1]^1]),algo)
    except InvalidSignature:
        pass
    else:
        raise ValueError("Tamper check failed")
    out=root/"dist"/"ota"/base
    out.mkdir(exist_ok=True,parents=True)
    name="MoonBud-S3-216"+channel+"-ota"
    image,manifest=out/(name+".bin"),out/(name+".mbu")
    if image.exists() or manifest.exists():
        if image.read_bytes()!=app or manifest.read_bytes()[:51]!=meta:
            raise ValueError("OTA files already exist for this version")
        key.public_key().verify(manifest.read_bytes()[51:],meta,algo)
    else:
        image.write_bytes(app)
        manifest.write_bytes(meta+signature)
    print("PASS signed OTA",version,len(app),hashlib.sha256(app).hexdigest())

if __name__=="__main__":
    p=argparse.ArgumentParser()
    g=p.add_mutually_exclusive_group()
    g.add_argument("--init",action="store_true")
    g.add_argument("--community",action="store_true")
    args=p.parse_args()
    if args.init:init()
    else:package(args.community)
