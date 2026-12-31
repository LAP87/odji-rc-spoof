#!/usr/bin/env python3
"""Host installer/uninstaller for the N3 odji-rc-spoof product (exploit bootstrap).

Requires: pyusb, OpenDJI tools/duml (set OPENDJI_PATH), adb, a connected N3
(e3t_zv300, 2ca3:0020 with Goggles_N3 product string).

Usage:
  python3 product/deploy_n3.py install --mod /path/to/mod_neo2_rc_spoof.so
  python3 product/deploy_n3.py uninstall
  python3 product/deploy_n3.py status
"""
import argparse, hashlib, io, os, re, struct, subprocess, sys, tarfile, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OPENDJI = os.environ.get("OPENDJI_PATH", "/home/lenny/Projekt/OpenDJI")
sys.path.insert(0, os.path.join(OPENDJI, "tools", "duml"))

def build_dcs_tar(tag, scripts):
    """DCS tar: each file payload must be <471 bytes (prior importer constraint)."""
    entries = []
    for path, data in scripts.items():
        if len(data) >= 471:
            raise ValueError(f"DCS tar payload too large for {path}: {len(data)}")
        entries.append((path, data, 0o755))
    for d in range(4):
        for i in range(1, 5):
            entries.append((f"./../../../blackbox/system/sys_perf/{d}/ktop.log.999990{i};x=${{PATH:0:1}};sh ${{x}}data${{x}}dji${{x}}b.sh", b"", 0o644))
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w", format=tarfile.USTAR_FORMAT) as tf:
        for nm, data, mode in entries:
            ti = tarfile.TarInfo(nm); ti.size = len(data); ti.mode = mode; ti.mtime = 0; ti.uid = 0; ti.gid = 0
            tf.addfile(ti, io.BytesIO(data))
    raw = bytearray(buf.getvalue())
    target = 20480
    if len(raw) > target:
        target = ((len(raw) + 511) // 512) * 512
    raw += b"\0" * (target - len(raw))
    assert all(raw[i+471:i+512] == bytes(41) for i in range(0, len(raw), 512))
    return bytes(raw)

def dcs_upload_tar(tag, tar_data):
    import usb.core, usb.util
    from duml.client import DumlClient
    from duml.transport import UsbTransport
    from duml.frame import Frame, encode, decode_stream
    NAME = f"odji_{tag}.tar"
    devs = list(usb.core.find(find_all=True, idVendor=0x2ca3, idProduct=0x0020) or [])
    n3 = [d for d in devs if "Goggles_N3" in (d.product or "")]
    if len(n3) != 1:
        raise RuntimeError(f"expected one N3 DCS interface; got {[(d.bus,d.address,d.product) for d in devs]}")
    d = n3[0]
    try: d.detach_kernel_driver(4)
    except Exception: pass
    usb.util.claim_interface(d, 4)
    try:
        t = UsbTransport(d, iface=4, ep_out=0x04, ep_in=0x85)
        c = DumlClient(t, source=0x2a, seq=0x1800)
        PREFIX = "msg_send host_id=0x1704 cmd_set=0x0 cmd_id=0x2a data=0x"
        def shell8e(cmd, timeout=10.0):
            seq = c._next_seq()
            t.write(encode(Frame(0x2a,0x8e,seq,1,0x00,0x89,cmd.encode()+b"\0")))
            deadline = time.monotonic()+timeout; outs=[]
            while time.monotonic() < deadline:
                chunk = t.read(100)
                if not chunk: continue
                c.buffer += chunk
                while True:
                    try: fr, used = decode_stream(bytes(c.buffer))
                    except Exception: break
                    del c.buffer[:used]
                    if fr.cmd_set==0 and fr.cmd_id==0x8a and fr.sender==0x8e:
                        outs.append(fr)
                        if b"msg_send end" in fr.payload: return outs
            raise TimeoutError("shell timeout")
        def parse_resp(outs):
            txt = b"".join(fr.payload for fr in outs).decode("latin1", errors="replace")
            if "msg send error" in txt: raise RuntimeError(txt[-200:])
            m = re.findall(r"resp_data:\r?\n([0-9a-f ]*)\r?\n", txt, re.S)
            if not m: raise RuntimeError("no resp_data: "+txt[-200:])
            hx = m[-1].replace(" ","").replace("\r","").replace("\n","")
            return bytes.fromhex(hx) if hx else b""
        def dcs(cs, ci, p, timeout=10.0):
            if cs == 0 and ci == 0x2a: return parse_resp(shell8e(PREFIX + p.hex(), timeout))
            return parse_resp(shell8e(f"msg_send host_id=0x1704 cmd_set=0x{cs:x} cmd_id=0x{ci:x} data=0x{p.hex()}", timeout))
        print(f"DCS upload {NAME} ({len(tar_data)} B)")
        for bi in range(0, len(tar_data), 512):
            num = bi//512; blk = tar_data[bi:bi+512]; total = bi+512
            p1 = bytes([1]) + struct.pack("<I", total) + bytes([len(NAME)+1]) + NAME.encode() + b"\0" + bytes([0,3,0,0,2])
            r1 = dcs(0,0x2a,p1); assert r1 and r1[0] == 0, (num, r1)
            r2 = dcs(0,0x2a,bytes([2]) + struct.pack("<I",0) + blk[:471]); assert r2 and r2[0] == 0, (num, r2)
            r3 = dcs(0,0x2a,bytes([3]) + hashlib.md5(blk).digest()); assert r3 == b"\x00", (num, r3)
        src = f"/data/export/exported/{NAME}".encode()
        p2 = bytes([2]) + struct.pack("<H", len(src)) + src + b"\0"
        r = dcs(0x50,0x10,p2); assert r == b"\x00\x02", r
        fn = NAME.encode(); p8 = bytes([8]) + struct.pack("<H", len(fn)) + fn + b"\0"
        dcs(0x50,0x10,p8,timeout=20.0)
    finally:
        usb.util.release_interface(d, 4)

def adb_tid(timeout=90):
    end = time.time()+timeout
    while time.time() < end:
        out = subprocess.run(["adb","devices","-l"],capture_output=True,text=True).stdout
        for line in out.splitlines():
            if "product:e3t_zv300" in line:
                m = re.search(r"transport_id:(\d+)", line)
                if m: return m.group(1)
        time.sleep(2)
    raise RuntimeError("N3 ADB device not found (DCS bootstrap failed or device asleep)")

def adb(tid, args, check=True, input=None):
    return subprocess.run(["adb","-t",tid]+args, capture_output=True, text=True, input=input, check=check)

def ensure_root(tid):
    out = adb(tid, ["shell","id"], check=False).stdout
    if "uid=0" in out: return
    adb(tid, ["root"], check=False)
    time.sleep(2)
    tid2 = adb_tid(30); adb(tid2, ["wait-for-device"], check=False)
    out = adb(tid2, ["shell","id"], check=False).stdout
    if "uid=0" not in out: raise RuntimeError(f"ADB not root: {out}")
    return tid2

def cmd_install(args):
    mod = args.mod
    if not os.path.isfile(mod): raise SystemExit(f"missing mod: {mod}")
    print("Stage 1: DCS bootstrap root ADB (USB-only, no TCP ADB)")
    boot = b'''#!/system/bin/sh
D=/data/local/odji
mkdir -p $D
setprop service.adb.tcp.port ""
setprop persist.adb.tcp.port ""
setprop service.adb.root 1
setprop sys.usb.config none
sleep 1
setprop sys.usb.config rndis,mass_storage,bulk,acm,adb
echo bootstrap > $D/bootstrap_adb.txt
'''
    dcs_upload_tar("product_boot", build_dcs_tar("product_boot", {"./../../../data/dji/b.sh": boot}))
    tid = adb_tid(90); tid = ensure_root(tid) or tid
    print("ADB transport_id", tid)
    print("Stage 2: push payload")
    adb(tid, ["shell","mkdir -p /data/local/odji/backup"])
    for name in sorted(os.listdir(os.path.join(HERE,"device"))):
        if not name.endswith(".sh"): continue
        adb(tid, ["push", os.path.join(HERE,"device",name), f"/data/local/odji/{name}"])
        adb(tid, ["shell","chmod","755",f"/data/local/odji/{name}"])
    adb(tid, ["push", mod, "/data/local/odji/mod_neo2_rc_spoof.new.so"])
    adb(tid, ["shell","chmod","755","/data/local/odji/mod_neo2_rc_spoof.new.so"])
    adb(tid, ["shell","touch","/data/local/odji/product_install.pending"])
    md5 = hashlib.md5(open(mod,"rb").read()).hexdigest()
    print("Stage 3: DCS trigger install.sh (root/remount/vendor)")
    trig = b'''#!/system/bin/sh
D=/data/local/odji
[ -f $D/product_install.pending ] || exit 0
rm -f $D/product_install.pending
sh $D/odji-install.sh > $D/install_trigger.txt 2>&1
'''
    dcs_upload_tar("product_install", build_dcs_tar("product_install", {"./../../../data/dji/b.sh": trig}))
    end = time.time()+90
    ok = False
    while time.time() < end:
        r = adb(tid, ["shell","grep -a -c 'done' /data/local/odji/install.log 2>/dev/null"], check=False)
        if "1" in r.stdout or "3" in r.stdout or "2" in r.stdout:
            v = adb(tid, ["shell","md5sum /vendor/mod_neo2_rc_spoof.so"], check=False).stdout
            if md5 in v: ok = True; break
        time.sleep(2)
    if not ok:
        print(adb(tid,["shell","cat /data/local/odji/install.log /data/local/odji/install_trigger.txt 2>&1"],check=False).stdout)
        raise SystemExit("install verification failed")
    print("Installed. md5:", md5)
    print(adb(tid,["shell","cat /data/local/odji/install.state; sh /data/local/odji/odji-ctl.sh status"],check=False).stdout)

def cmd_uninstall(args):
    print("DCS trigger uninstall (restore pre-install vendor mod + fswitch=0x07 + remove hooks/flags)")
    trig = b'''#!/system/bin/sh
D=/data/local/odji
sh $D/odji-uninstall.sh > $D/uninstall_trigger.txt 2>&1
'''
    dcs_upload_tar("product_uninstall", build_dcs_tar("product_uninstall", {"./../../../data/dji/b.sh": trig}))
    time.sleep(5)
    try:
        tid = adb_tid(15)
        print(adb(tid,["shell","cat /data/local/odji/uninstall.log 2>/dev/null; echo ====; md5sum /vendor/mod_neo2_rc_spoof.so; cat /data/local/odji/backup/fswitch.restore.txt 2>/dev/null | tail -8"],check=False).stdout)
    except Exception as e:
        print("ADB not available after uninstall (expected if stock UI restarted):", e)

def cmd_status(args):
    tid = adb_tid(15)
    print(adb(tid,["shell","sh /data/local/odji/odji-ctl.sh status"],check=False).stdout)

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    pi = sub.add_parser("install"); pi.add_argument("--mod", required=True); pi.set_defaults(func=cmd_install)
    pu = sub.add_parser("uninstall"); pu.set_defaults(func=cmd_uninstall)
    ps = sub.add_parser("status"); ps.set_defaults(func=cmd_status)
    a = ap.parse_args(); a.func(a)
