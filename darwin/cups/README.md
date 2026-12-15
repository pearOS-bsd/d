# cups: printing with upstream CUPS at the Mac's paths

The Mac prints through CUPS (`org.cups.cupsd`, socket `/private/var/run/cupsd`, config `/private/etc/cups`, `/usr/libexec/cups`, `/usr/share/cups`).  Apple's cupsd is upstream
OpenPrinting CUPS plus Apple's filters, so ours is upstream CUPS (FreeBSD `print/cups`, 2.4.x) installed at those paths: no protocol of our own.
The clients are the Mac's `libcups` / PrintCore (cache disk for now) and the command line tools.

* `cupsd.conf`, `cups-files.conf`: our configuration at the Mac's paths (written from the CUPS documentation).
* `launchd/org.cups.cupsd.plist`: the job, launchd owns the socket.
* `test/smoke.sh`: a private cupsd, a queue on a TCP printer, a raw job, byte compare.  Result on the build VM (FreeBSD, cups 2.4.20): 6 of 6 ok.

Not done: install into the image (iso manifest has the paths, the files come from Apple's cache today), PrintCore / PrintingUI against our cupsd, filters for PDF (cups-filters / pdftops), A/B of `lpstat` of the Mac against ours.
