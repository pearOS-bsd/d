#!/bin/sh
# Unit test of pbs's reading of NSServices (the transformation of an Info.plist into the Services property list, -read_bundle) on a machine that runs Mach-O programs:
#   sh unit.sh PBS_BINARY SSH_COMMAND       e.g.  sh unit.sh out/pbs "ssh -p 2229 alex@localhost"    (the Mac VM)     "ssh -p 2224 root@localhost"  (the GPU VM)
# The fixtures (bundles with NSServices of every kind, a malformed one, a bundle without services) are made here, copied over, read by `pbs -read_bundle`,
# and the answers (PBS_DUMP_FILE: the binary property list) are checked here with python: the keys that Apple's pbs makes (research: darwin/pbs/README.md), the
# lower-cased keys, NSMenuItem / NSKeyEquivalent as dictionaries, NSSendTypes or NSLanguages, the NSUUID (HMAC-SHA1 of the index with the SHA1 of the UTF-16 path).
set -e
PBS="${1:?pbs binary}"; SSH="${2:?ssh command}"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
python3 - "$T" <<'PY'
import os, plistlib, sys
t = sys.argv[1]
def bundle(name, info, exe=True):
    d = os.path.join(t, "fx", name, "Contents"); os.makedirs(d)
    plistlib.dump(info, open(os.path.join(d, "Info.plist"), "wb"))
base = lambda ident: {"CFBundleIdentifier": ident, "CFBundleName": ident.split(".")[-1], "CFBundleVersion": "1", "CFBundlePackageType": "APPL"}
svc = base("xyz.pearos.pbsunit.svc"); svc["NSServices"] = [
    {"NSMenuItem": {"default": "Unit/First"}, "NSMessage": "first", "NSPortName": "Unit", "NSSendTypes": ["NSStringPboardType"], "NSReturnTypes": ["NSStringPboardType"], "NSKeyEquivalent": {"default": "F"}},
    {"nsmenuitem": "Unit/Second", "nsmessage": "second", "nsportname": "Unit", "NSSendFileTypes": ["public.plain-text"], "NSSendTypes": ["public.plain-text"], "NSRequiredContext": {"NSTextContent": "FilePath"}, "NSTimeout": "600000", "NSRestricted": False, "NSUserData": "u"},
    {"NSMessage": "Apple", "NSSpellChecker": "Unit", "NSLanguages": ["en", "fr"], "NSPortName": "UnitSpell", "NSMenuItem": {}, "NSKeyEquivalent": {}},
    {"NSMessage": "third", "NSPortName": "Unit", "NSMenuItem": {"default": "Unit/Third"}, "NSSendTypes": ["NSStringPboardType"], "NSLanguages": ["xx"], "NSIconName": "Icon", "NSShouldActivateForServiceRequest": True, "NSForbiddenContext": {"NSApplicationIdentifier": "com.apple.finder"}},
]
bundle("Svc.app", svc)
bad = base("xyz.pearos.pbsunit.bad"); bad["NSServices"] = [{"NSMessage": ["not", "a", "string"], "NSMenuItem": {"default": "Bad"}}]
bundle("Bad.app", bad)
none = base("xyz.pearos.pbsunit.none"); bundle("None.app", none)
PY
$SSH 'rm -rf /tmp/pbsunit && mkdir -p /tmp/pbsunit' && ( cd "$T/fx" && tar cf - . ) | $SSH 'tar xf - -C /tmp/pbsunit'
scp_back() { $SSH "cat $1" > "$2"; }
$SSH "cat > /tmp/pbsunit/pbs && chmod 755 /tmp/pbsunit/pbs" < "$PBS"
for b in Svc Bad None; do $SSH "cd /tmp/pbsunit && PBS_DUMP_FILE=/tmp/pbsunit/$b.bin ./pbs -read_bundle /tmp/pbsunit/$b.app > /tmp/pbsunit/$b.log 2>&1; rm -f /tmp/pbsunit/$b.bin.keep"; scp_back /tmp/pbsunit/$b.bin "$T/$b.bin" 2>/dev/null || : > "$T/$b.bin"; scp_back /tmp/pbsunit/$b.log "$T/$b.log"; done
$SSH 'cd /tmp/pbsunit && ./pbs 2>&1; echo "exit $?"' > "$T/usage.txt" || true
SSHPATH=$($SSH 'cd /tmp/pbsunit && pwd -P') python3 - "$T" <<'PY'
import hashlib, hmac, plistlib, struct, sys, os
t = sys.argv[1]; fail = 0
def ck(ok, what):
    global fail
    print(("ok   " if ok else "FAIL ") + what)
    if not ok: fail += 1
d = plistlib.loads(open(os.path.join(t, "Svc.bin"), "rb").read())
ck(len(d) == 4, "Svc.app: four service dictionaries")
path = "/tmp/pbsunit/Svc.app"
for i, s in enumerate(d):
    key = hashlib.sha1(path.encode("utf-16")).digest()
    ck(s["NSUUID"] == hmac.new(key, struct.pack("<I", i), hashlib.sha1).digest(), "service %d: NSUUID = HMAC-SHA1(SHA1(UTF-16 path), index)" % i)
    ck(s["NSBundlePath"] == path and s["NSBundleIdentifier"] == "xyz.pearos.pbsunit.svc", "service %d: NSBundlePath and NSBundleIdentifier" % i)
    ck(isinstance(s["NSMenuItem"], dict) and isinstance(s["NSKeyEquivalent"], dict), "service %d: NSMenuItem and NSKeyEquivalent are dictionaries" % i)
ck(d[0]["NSMenuItem"] == {"default": "Unit/First"} and d[0]["NSKeyEquivalent"] == {"default": "F"}, "service 0: menu item and key equivalent under default")
ck(d[0]["NSMessage"] == "first" and d[0]["NSPortName"] == "Unit" and d[0]["NSSendTypes"] == ["NSStringPboardType"] and d[0]["NSReturnTypes"] == ["NSStringPboardType"], "service 0: NSMessage, NSPortName, NSSendTypes, NSReturnTypes")
ck(d[1]["NSMenuItem"] == {"default": "Unit/Second"} and d[1]["NSMessage"] == "second", "service 1: lower-case keys are read (nsmenuitem as one string -> default)")
ck(d[1]["NSSendFileTypes"] == ["public.plain-text"] and d[1]["NSRequiredContext"] == {"NSTextContent": "FilePath"} and d[1]["NSTimeout"] == "600000" and d[1]["NSUserData"] == "u", "service 1: file types, context, timeout, user data")
ck(d[1]["NSRestricted"] is False, "service 1: NSRestricted false stays false")
ck(d[2]["NSSpellChecker"] == "Unit" and d[2]["NSMessage"] == "Unit" and d[2]["NSLanguages"] == ["en", "fr"] and "NSSendTypes" not in d[2], "service 2: a spell checker keeps NSSpellChecker, NSMessage is its name, NSLanguages")
ck(d[3]["NSSendTypes"] == ["NSStringPboardType"] and "NSLanguages" not in d[3], "service 3: NSSendTypes wins over NSLanguages")
ck(d[3]["NSIconName"] == "Icon" and d[3]["NSShouldActivateForServiceRequest"] is True and d[3]["NSForbiddenContext"] == {"NSApplicationIdentifier": "com.apple.finder"}, "service 3: icon, activation, forbidden context")
ck(os.path.getsize(os.path.join(t, "Bad.bin")) == 0 or plistlib.loads(open(os.path.join(t, "Bad.bin"), "rb").read()) == [], "Bad.app: malformed NSServices give no service")
ck("Malformed Services entries" in open(os.path.join(t, "Bad.log")).read(), "Bad.app: the log says Malformed Services entries")
n = os.path.join(t, "None.bin")
ck(os.path.getsize(n) == 0 or plistlib.loads(open(n, "rb").read()) == [], "None.app: no service")
ck("Usage: pbs [-debug] [-dump] [-dump_cache] [-read_bundle file] [-update] [-flush] language1 language2..." in open(os.path.join(t, "usage.txt")).read() and "exit 1" in open(os.path.join(t, "usage.txt")).read(), "no argument: the usage line and exit status 1")
print("FAILED" if fail else "PASSED"); sys.exit(1 if fail else 0)
PY
