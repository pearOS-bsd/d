#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
# Builds services.tsv (and summary.json) of the services inventory: every launchd job and XPC service of macOS 26.7.2 and the state of each on pearOS.
#
#   python3 build-table.py --mac MACDIR [--cache cachenames.json] [--repos ~/pearOS] --out OUTDIR
#
# MACDIR is a scratch directory OUTSIDE any repository with the property lists copied from a Mac (Apple's files never go into a repository):
#   MACDIR/l/System/Library/{LaunchDaemons,LaunchAgents}/*.plist   (copied with tar, symlinks into the cryptexes dereferenced)
#   MACDIR/x/**/*.xpc/Contents/Info.plist                          (the XPC services of frameworks and system applications)
# CACHE (optional) is a JSON {string: [image paths]} of the "com.apple.*"-like C strings of the dyld shared cache (scan-cache-names.py): who asks for a name.
# The output has only names, labels, programs, Mach service names and our own derived classes: no Apple file content.
import argparse, collections, glob, json, os, plistlib, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rules, state

HOT_FW = set('''AppKit Foundation CoreFoundation CoreServices LaunchServices Security SystemConfiguration CFNetwork IOKit HIServices HIToolbox CoreGraphics SkyLight
QuartzCore CoreText ImageIO libxpc.dylib libsystem_info.dylib libsystem_notify.dylib libsystem_trace.dylib libsystem_configuration.dylib libsystem_coreservices.dylib
libsystem_secinit.dylib libsystem_containermanager.dylib libsystem_kernel.dylib libsystem_c.dylib libdispatch.dylib libobjc.A.dylib CoreAudio AudioToolbox
QuickLook QuickLookUI DiskArbitration ApplicationServices CoreData UIFoundation IconServices CoreUI MediaRemote UserNotifications RunningBoardServices
FrontBoardServices BackBoardServices TCC ViewBridge CoreDisplay CoreSVG Metal MetalKit CoreAnimation OpenDirectory ColorSync FSEvents CarbonCore
SharedFileList CoreSpotlight Metadata TextInput InputMethodKit CoreWiFi CoreWLAN CoreBluetooth IOBluetooth SecurityFoundation LocalAuthentication'''.split())


def load_plist(path):
    raw = open(path, 'rb').read()
    try:
        return plistlib.loads(raw)
    except Exception:
        raw = re.sub(rb'<\?xml version=([0-9.]+) ', rb'<?xml version="\1" ', raw)   # one Apple file has a broken declaration
        try: return plistlib.loads(raw)
        except Exception: return None


def img_short(p):
    m = re.search(r'/([^/]+)\.framework/', p)
    return m.group(1) if m else os.path.basename(p)


def trigger_of(p, kind):
    if p.get('Disabled'): t = 'disabled'
    elif p.get('RunAtLoad'): t = 'RunAtLoad'
    elif p.get('KeepAlive'): t = 'KeepAlive'
    elif p.get('Sockets') or p.get('inetdCompatibility'): t = 'socket'
    elif p.get('StartCalendarInterval') or p.get('StartInterval'): t = 'timer'
    elif p.get('WatchPaths') or p.get('QueueDirectories'): t = 'path'
    elif p.get('LaunchEvents'): t = 'event'
    elif p.get('MachServices'): t = 'on-demand'
    else: t = 'none'
    if p.get('RunAtLoad') and p.get('KeepAlive'): t = 'RunAtLoad+KeepAlive'
    return t


def runas_of(p, kind):
    u = p.get('UserName')
    if u: return str(u)
    if kind == 'daemon': return 'root'
    st = p.get('LimitLoadToSessionType')
    if isinstance(st, list): st = '+'.join(st)
    return 'user:' + (st or 'Aqua')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--mac', required=True); ap.add_argument('--cache'); ap.add_argument('--repos', default=os.path.expanduser('~/pearOS')); ap.add_argument('--out', required=True); ap.add_argument('--wire', help='program-wire.tsv: program path, nsxpc=N, xpc=N, mach=N (counts of strings in the daemon file, from a Mac)'); ap.add_argument('--live', help='dir with live-system.txt and live-gui.txt: `launchctl print system|gui/UID` services blocks of the (signed-out) Mac')
    a = ap.parse_args()
    cache = json.load(open(a.cache)) if a.cache else {}
    ours = state.load_ours(a.repos)
    live = {'daemon': {}, 'agent': {}}
    if a.live:
        for kind, fn in (('daemon', 'live-system.txt'), ('agent', 'live-gui.txt')):
            for line in open(os.path.join(a.live, fn)):
                m = re.match(r'\s+(\d+)\s+\S+\s+(\S+)\s*$', line)
                if m: live[kind][m.group(2)] = 'running' if m.group(1) != '0' else 'idle'
    wire = {}
    if a.wire:
        for line in open(a.wire):
            q = line.rstrip('\n').split('\t')
            if len(q) >= 4:
                f = {x.split('=')[0]: int(x.split('=')[1]) for x in q[1:4]}
                wire[q[0]] = 'nsxpc' if f['nsxpc'] else 'xpc-dict' if f['xpc'] else 'mach' if f['mach'] else 'unknown'
    rows = []
    # launchd jobs
    for kind, sub in (('daemon', 'LaunchDaemons'), ('agent', 'LaunchAgents')):
        for f in sorted(glob.glob(f'{a.mac}/l/System/Library/{sub}/*.plist')):
            p = load_plist(f)
            if not p or 'Label' not in p: continue
            prog = p.get('Program') or (p.get('ProgramArguments') or [''])[0]
            ms = sorted((p.get('MachServices') or {}).keys())
            hw = bool(p.get('LimitLoadToHardware'))
            rows.append(dict(kind=kind, label=p['Label'], plist=os.path.basename(f), program=prog, runas=runas_of(p, kind), trigger=trigger_of(p, kind), ms=ms, hwkeys=hw, extra=''))
    # XPC services of frameworks and applications
    for f in sorted(glob.glob(f'{a.mac}/x/**/Info.plist', recursive=True)):
        p = load_plist(f)
        if not p or 'CFBundleIdentifier' not in p: continue
        rel = '/' + os.path.relpath(f, f'{a.mac}/x')
        owner = re.sub(r'/(Versions/[A-Z]/)?XPCServices/.*$', '', rel).replace('.fwk', '.framework')   # .fwk: the test fixture (hygiene refuses framework folders)
        owner = re.sub(r'/Contents/XPCServices/.*$', '', owner)
        xs = p.get('XPCService') or {}
        bid = p['CFBundleIdentifier']
        rows.append(dict(kind='xpc', label=bid, plist=os.path.basename(os.path.dirname(os.path.dirname(f))), program=owner + ' :: ' + p.get('CFBundleExecutable', ''),
                         runas='xpc:' + str(xs.get('ServiceType', 'Application')), trigger='on-demand', ms=[bid], hwkeys=False, extra=owner))
    seen = set(); out = []
    for r in rows:
        k = (r['kind'], r['label'], r['program'])
        if k in seen: continue
        seen.add(k)
        c, sc = rules.classify(r['label'], r['hwkeys'])
        if r['kind'] == 'xpc':
            c, sc = rules.classify_xpc(r['label'], r['extra'], r['hwkeys']) if hasattr(rules, 'classify_xpc') else (c, sc)
        # who asks for the names (static: strings of the dyld shared cache images)
        names = r['ms'] or [r['label']]
        req = collections.Counter()
        for n in names + ([r['label']] if r['label'] not in names else []):
            for im in cache.get(n, []): req[img_short(im)] += 1
        owner_tokens = set(re.findall(r'[A-Za-z]+', r['program'] + ' ' + r['label']))
        reqs = [x for x in req if x not in owner_tokens and x.replace('.framework', '') not in owner_tokens]
        hot = [x for x in reqs if x in HOT_FW]
        st, where = state.state_of(r, ours)
        r['wire'] = wire.get(r['program'], '')
        r['mac'] = live.get(r['kind'], {}).get(r['label'], 'not-loaded' if a.live and r['kind'] != 'xpc' else '')
        r.update(cls=c, sub=sc, requested=reqs[:8], nreq=len(reqs), hot=hot[:5], state=st, where=where)
        out.append(r)
    # one row per label per kind; shell profile and tier
    for r in out:
        r['shell'] = state.shell_profile(r) if r['cls'] == 'cloud' else ''
        r['tier'] = state.tier(r)
    out.sort(key=lambda r: (r['tier'], r['cls'], r['label']))
    os.makedirs(a.out, exist_ok=True)
    cols = ['tier', 'kind', 'class', 'subclass', 'label', 'program', 'runas', 'trigger', 'mach_services', 'requested_by', 'n_req', 'hot_clients', 'pearos_state', 'pearos_where', 'shell_profile', 'cost', 'signed_out_mac', 'wire_static']
    with open(f'{a.out}/services.tsv', 'w') as fh:
        fh.write('\t'.join(cols) + '\n')
        for r in out:
            fh.write('\t'.join([str(r['tier']), r['kind'], r['cls'], r['sub'], r['label'], r['program'], r['runas'], r['trigger'], ';'.join(r['ms']), ';'.join(r['requested'][:6]), str(r['nreq']),
                                ';'.join(r['hot']), r['state'], r['where'], r['shell'], state.cost(r), r['mac'], r['wire']]) + '\n')
    # the empty shells: every Mach service name of a cloud row that nothing answers yet, for emptyshelld (system = daemons, user = agents and XPC services)
    for dom, kinds in (('system', ('daemon',)), ('user', ('agent', 'xpc'))):
        seen_names = set()
        with open(f'{a.out}/shell-{dom}.tab', 'w') as fh:
            fh.write('# generated by build-table.py from services.tsv: cloud and account services that need an empty shell (domain: %s)\n# NAME\tMODE   (profile: see docs development/SERVICES-INVENTORY.md; keys are added only where the signed-out reply was measured)\n' % dom)
            for r in out:
                if r['cls'] != 'cloud' or r['kind'] not in kinds or state.is_done(r['state']) or r['state'] in ('ours-branch', 'apple-cache-disk'): continue
                for n in (r['ms'] or [r['label']]):
                    if n in seen_names: continue
                    seen_names.add(n); fh.write(f"{n}\treply\t# {r['shell']}\n")
    cnt = collections.Counter((r['cls'], r['state']) for r in out)
    summ = dict(total=len(out), distinct_labels=len({r['label'] for r in out}), distinct_mach_names=len({n for r in out for n in (r['ms'] or [r['label']])}), by_kind=collections.Counter(r['kind'] for r in out), by_class=collections.Counter(r['cls'] for r in out), by_state=collections.Counter(r['state'] for r in out),
                class_by_state={c: {s: n for (cc, s), n in cnt.items() if cc == c} for c in sorted({k[0] for k in cnt})}, by_tier=collections.Counter(r['tier'] for r in out))
    json.dump(summ, open(f'{a.out}/summary.json', 'w'), indent=1, sort_keys=True)
    print(json.dumps(summ, indent=1, sort_keys=True))


if __name__ == '__main__':
    main()
