# SPDX-License-Identifier: BSD-2-Clause
# The pearOS side of the services inventory: which of our job plists / stand-ins / FreeBSD services answers a label or Mach service name of the Mac,
# the empty-shell profile of the cloud class, the work tier and a cost estimate.  Everything here is read from our repositories (origin/main and unmerged feat/* branches).
import os, plistlib, re, subprocess

# names answered by stand-ins started on the command line of launchd (iso/overlay/etc-rc.d-wsbsd_macstack, d/darwin/lsd-stub, svc-stub, xpcstub, carender-stub, wsbridge, hid-stub)
STANDIN = {
 # lsd-stub (d/darwin/lsd-stub: canned answers of the Mac's services, see its README)
 'com.apple.bird': 'lsd-stub', 'com.apple.bird.token': 'lsd-stub', 'com.apple.fonts': 'lsd-stub', 'com.apple.lsd.mapdb': 'lsd-stub', 'com.apple.metadata.mds': 'lsd-stub',
 'com.apple.pasteboard.1': 'lsd-stub', 'com.apple.pluginkit.pkd': 'lsd-stub', 'com.apple.quicklook.QuickLookUIService': 'lsd-stub', 'com.apple.quicklook.ThumbnailsAgent': 'lsd-stub',
 'com.apple.runningboard': 'lsd-stub', 'com.apple.talagent': 'lsd-stub', 'com.apple.uiintelligencesupport.agent': 'lsd-stub', 'com.apple.ViewBridgeAuxiliary': 'lsd-stub',
 'com.apple.widget-observation': 'lsd-stub', 'com.apple.containermanagerd': 'lsd-stub', 'com.apple.coreservices.asn': 'lsd-stub',
 # svc-stub (answers every request with success)
 'com.apple.SystemConfiguration.configd': 'svc-stub', 'com.apple.CoreServices.coreservicesd': 'svc-stub',
 # the others
 'com.apple.CARenderServer': 'carender-stub', 'com.apple.windowserver.active': 'wsbridge', 'com.apple.iohideventsystem': 'IOKit/hid-stub',
 'com.apple.SafariPlatformSupport.Helper': 'xpcstub',
}
# FreeBSD's own programs do the job of these (rc.d), at the Mac's paths where a Mac program needs them
FREEBSD = {
 'com.apple.syslogd': 'syslogd', 'com.apple.getty': 'getty', 'com.openssh.sshd': 'sshd (rc.d wsbsd_ssh)', 'com.vix.cron': 'cron', 'com.apple.atrun': 'atrun', 'com.apple.rpcbind': 'rpcbind',
 'com.apple.nfsd': 'nfsd', 'com.apple.statd.notify': 'rpc.statd', 'com.apple.lockd': 'rpc.lockd', 'com.apple.ftp-proxy': 'ftp-proxy', 'com.apple.tftpd': 'tftpd', 'com.apple.newsyslog': 'newsyslog',
 'com.apple.auditd': 'auditd', 'com.apple.pfctl': 'pf', 'com.apple.pfd': 'pf', 'com.apple.locate': 'locate.updatedb', 'com.apple.uucp': 'uucp', 'com.apple.ntalkd': 'ntalkd',
 'com.apple.dynamic_pager': 'swap (FreeBSD)', 'com.apple.sntpd': 'ntpd', 'com.apple.timed': 'ntpd', 'com.apple.nfsconf': 'nfs', 'com.apple.postfix.master': 'postfix', 'com.apple.postfix.newaliases': 'postfix',
 'org.cups.cupsd': 'd/darwin/cups (upstream CUPS)', 'org.cups.cups-lpd': 'cups', 'com.apple.smbd': 'samba (not shipped)',
}
# Apple's open source built by us, and jobs of ours that the plists do not tell
OSS = {'com.apple.diskarbitrationd': 'd/darwin/diskarbitrationd (Apple OSS, unmodified)'}
MANUAL = {
 'com.apple.notifyd': ('ours-real', 'd/darwin/notifyd'), 'com.apple.WindowServer': ('ours-real', 'WindowServer + SkyLight'),
 'com.apple.airportd': ('ours-real', 'iso overlay rc.d/airportd'), 'com.apple.mDNSResponder.reloaded': ('ours-real', 'd/darwin/mdnsresponder'),
 'com.apple.coreservicesd': ('ours-real', 'd/darwin/coreservicesd (the image still uses the Mac\'s binary)'),
 'com.apple.Finder': ('ours-app', 'apps/finder-cocoa (image runs Apple\'s Finder from the cache disk)'),
 'com.apple.loginwindow': ('ours-app', 'apps/loginwindow'),
 'com.apple.diskarbitrationd': ('apple-oss-built', 'd/darwin/diskarbitrationd (Apple OSS, unmodified)'),
 'com.apple.audio.AudioComponentRegistrar': ('apple-cache-disk', 'd/darwin/coreaudiod jobs (Mac binary)'),
 'com.apple.audio.systemsoundserverd': ('apple-cache-disk', 'macdeps system-resources.sh'),
 'com.apple.bsd.dirhelper': ('ours-real', 'd/darwin/launchd (built in: /var/folders)'),
 'com.apple.bluetoothd': ('stand-in', 'IOBluetooth repo + rc.d wsbsd_bluetooth (no bluetoothd wire yet)'),
}
HOT_TOKENS = '''cfprefsd.daemon cfprefsd.agent lsd.mapdb lsd.modifydb coreservices.launchservicesd coreservices.appleevents coreservices.sharedfilelistd.xpc iconservicesagent iconservices
iconservices.store CARenderServer windowserver.active windowmanager wallpaper runningboard usernoted.dock analyticsd tccd.system DiskArbitration.diskarbitrationd CoreServices.coreservicesd
carboncore.csnameddata FSEvents pasteboard.1 fonts system.opendirectoryd.libinfo system.notification_center distributed_notifications containermanagerd PowerManagement.control
SystemConfiguration.configd metadata.mds bird pluginkit.pkd extensionkit.pkd quicklook.ThumbnailsAgent quicklook.QuickLookUIService uninstall.service dmd.policy backlightd
widget-observation iohideventsystem axserver coredrag notifyd.matching secinitd trustd securityd secd cfnetwork.cfnetworkagent nsurlsessiond usernotifications.usernotificationservice
coreservices.uiagent coreservices.useractivityd mediaremoted audio.audiohald audio.coreaudiod audiomxd'''.split()


def load_ours(repos):
    """label/Mach names of our job plists: origin/main of every repo, plus unmerged feat/* and fix/* branches."""
    res = []

    def git(repo, *a):
        return subprocess.run(['git', '-C', f'{repos}/{repo}'] + list(a), capture_output=True).stdout
    for repo in sorted(os.listdir(repos)):
        if not os.path.exists(f'{repos}/{repo}/.git'): continue
        refs = ['origin/main']
        for b in git(repo, 'branch', '-r').decode().split():
            if b.startswith(('origin/feat/', 'origin/fix/')): refs.append(b)
        main = set()
        for ref in refs:
            for f in git(repo, 'ls-tree', '-r', '--name-only', ref).decode().split('\n'):
                if not f.endswith('.plist') or '/launchd/' not in '/' + f or '/test' in f or 'upstream/' in f or 'wsbsd.Terminal' in f or 'com.wsbsd.' in f: continue
                if ref == 'origin/main': main.add(f)
                elif f in main: continue
                try: p = plistlib.loads(git(repo, 'show', f'{ref}:{f}').replace(b'@USER@', b'user'))
                except Exception: continue
                prog = (p.get('ProgramArguments') or [p.get('Program') or ''])[0]
                res.append(dict(repo=repo, file=f, ref=ref, label=p.get('Label'), ms=sorted((p.get('MachServices') or {}).keys()), prog=prog))
    # apps that exist as directories of the apps repository
    apps = set(os.listdir(f'{repos}/apps')) if os.path.isdir(f'{repos}/apps') else set()
    return dict(jobs=res, apps=apps)


def _kind_of(e):
    p = e['prog']
    if e['repo'] == 'apps' or p.startswith('/usr/libexec/pearos/') and '.app/' in p: return 'ours-real'
    if p.startswith('/usr/libexec/pearos/') or p.startswith('/usr/sbin/coreaudiod') or p.startswith('/usr/libexec/trustd'): return 'ours-real'
    if p.startswith('/System/') or p.startswith('/tmp/big'): return 'apple-cache-disk'
    return 'ours-real'


def state_of(r, ours):
    label, names = r['label'], set(r['ms']) | {r['label']}
    if label in MANUAL: return MANUAL[label]
    best = None
    for e in ours['jobs']:
        if e['label'] in names or set(e['ms']) & names:
            st = _kind_of(e) if e['ref'] == 'origin/main' else 'ours-branch'
            where = f"{e['repo']}/{os.path.dirname(os.path.dirname(e['file'])) if '/launchd/' in e['file'] else e['file']}".rstrip('/') + ('' if e['ref'] == 'origin/main' else f" ({e['ref'][7:]}, unmerged)")
            rank = {'ours-real': 0, 'apple-oss-built': 0, 'apple-cache-disk': 2, 'ours-branch': 3}[st]
            if best is None or rank < best[0]: best = (rank, st, where)
    if best: return best[1], best[2]
    for n in sorted(names):
        if n in STANDIN: return 'stand-in', STANDIN[n]
        if n in FREEBSD: return 'freebsd-native', FREEBSD[n]
    # helper applications of /System/Library/CoreServices and /System/Applications: an app of ours with the same name
    m = re.search(r'/([^/]+)\.app/Contents/MacOS/', r['program']) if r['kind'] != 'xpc' else None
    if m:
        key = re.sub(r'[^a-z0-9]', '', m.group(1).lower())
        for d in ours['apps']:
            if re.sub(r'[^a-z0-9]', '', d.lower()).replace('cocoa', '') == key:
                return 'ours-app', f'apps/{d} (written; no launchd job of ours loads it)'
    return 'absent', ''


def shell_profile(r):
    l = re.sub(r'^com\.apple\.', '', r['label'])
    rules = [
     (r'^(apsd|AOSPushRelay|iCloudNotification|iCloudUserNotificationsd|diagnosticspushd|webkit\.webpushd|maps\.mapspushd)', 'PUSH-OFFLINE'),
     (r'^(akd|appleaccount|appleidsetupd|accountsd|amsaccountsd|storeaccountd|cdpd|AppSSO|AOS|adid|security\.cloudkeychainproxy|security\.keychain-circle|SecureBackup|protectedcloudstorage|keychainsharing|EscrowSecurityAlert|coreidvd)', 'ACCOUNTS-SIGNED-OUT'),
     (r'^(identityservicesd|idsfoundation|imagent|imcore|imautomatic|facetime|telephonyutilities|callhistory|CallHistory|sharingd|rapport|sidecar|mediacontinuityd|companiond|continuity)', 'IDS-OFFLINE'),
     (r'^(cloudd|ckdiscretionaryd|bird|cloudphoto|cloudsettings|icloud\.(?!find|search)|itunescloudd|syncdefaultsd|mediastream|photolibraryd)', 'CLOUDKIT-SIGNED-OUT'),
     (r'^(findmy|icloud\.find|icloud\.search|searchparty)', 'FINDMY-OFF'),
     (r'^(Siri|siri|assistant|corespeechd|speech\.|sirittsd|SiriTTS)', 'SIRI-DISABLED'),
     (r'^(analyticsagent|rtcreportingd|metrickitd|ecosystemanalyticsd|geoanalyticsd|inputanalyticsd|audioanalyticsd|osanalytics|SubmitDiagInfo|DiagnosticsReporter|diagnostics_agent|appleseed|securityuploadd|bosreporter|boswatcher|csrutil|symptomsd|gkreport|ReportMemory|ReportSystem|ReportCrash\.Root|systemstats|signpost|tracd|triald|sysdiagnose|spindump|tailspind|betaenrollment)', 'TELEMETRY-SINK'),
     (r'^(mdmclient|ManagedClient|devicemanagementclient|ManagedSettings|remotemanagement|RemoteManagement|ndoagent)', 'MDM-UNENROLLED'),
     (r'^(appstore|appstored|appstorecomponentsd|storeassetd|storedownloadd|storekitagent|storelegacy|storeuid|storereceiptinstaller|commerce|managedappdistribution|appinstalld|installd|AskPermission|asktod|askpermission|passd|financed|amsengagementd|amsondevicestoraged|amp\.|AMP|music|itunes)', 'STORE-SIGNED-OUT'),
     (r'^(softwareupdated|mobile\.softwareupdated|suhelperd|SoftwareUpdateNotificationManager|mobileassetd|languageassetd|uarpassetmanagerd|assetsubscriptiond|mobileactivationd|mobile\.obliteration|mobile\.NRDUpdated|mobile\.notification_proxy|mobile\.storage_mounter)', 'ASSET-UPDATE-NONE'),
     (r'^(coreduet|duet|intelligence|proactive|knowledge|biome|Biome|suggestd|searchtoold|corespotlight|spotlightknowledged|parsec|ap\.|adprivacyd|dprivacyd|ContextStore|contextstored|peopled|textunderstandingd|naturallanguaged|translationd|generativeexperiencesd|textcomposerd|ciphermld|modelmanagerd|modelcatalogd|ModelCatalog|mlhostd|mlruntimed|privatecloudcomputed|photoanalysisd|mediaanalysisd|sociallayerd|stickersd|shazamd|news|sportsd|tipsd|weatherd|maps|Maps|geod|routined|jetpackassetd|toolkitd|linkd|multiversed|reversetemplated)', 'LOCAL-INTELLIGENCE-EMPTY'),
    ]
    for rx, prof in rules:
        if re.search(rx, l): return prof
    return 'XPC-EMPTY'


def is_done(st):
    return st in ('ours-real', 'ours-app', 'apple-oss-built', 'freebsd-native')


def is_hot(r):
    if r['hot']: return True
    for n in set(r['ms']) | {r['label']}:
        for t in HOT_TOKENS:
            if n == 'com.apple.' + t or n.endswith('.' + t) and len(t) > 6 and '.' in t: return True
    return False


def tier(r):
    """0 done; 1 hit by programs we run now; 2 core; 3 common; 4 feature; 5 cloud (empty shell); 6 hardware."""
    if is_done(r['state']): return 0
    if r['state'] == 'apple-cache-disk' and r['cls'] not in ('core',): return 7        # works from the dev cache disk; replaced in the cache-free order
    if is_hot(r) and r['cls'] != 'hardware': return 1
    return {'core': 2, 'common': 3, 'feature': 4, 'cloud': 5, 'hardware': 6}[r['cls']]


def cost(r):
    if is_done(r['state']): return '-'
    if r['cls'] == 'cloud': return 'S (shell row)'
    if r['kind'] == 'xpc': return 'S-M'
    if re.search(r'(metadata\.mds|securityd|secd|locationd|installd|softwareupdated|bluetoothd|coreaudiod|WebKit|configd|nehelper|nesessionmanager|diskimages|storagekitd|kernelmanagerd|sysextd|endpointsecurity|syspolicy|amfi|MobileFileIntegrity|opendirectoryd|logd|containermanagerd|secinitd|sandboxd)', r['label']): return 'L'
    return 'M'
