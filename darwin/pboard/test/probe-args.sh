#!/bin/sh
# sh probe-args.sh DIR [apple|ours]: commands WITH arguments (pbwire's KEY=TYPE:VALUE mode); transcripts for the table in pbcore.c
# Apple's transcript: apple-26.7.2-args.txt.  Commands that are not here (set-expiration-date, set-is-excluded-from-history, make-generation-local,
# paste-general-notification) make an unentitled client's connection drop with every argument tried (about 40 variants of key and type): they
# probably need an entitlement; ours drops them too.
D="${1:?dir}"; S="${2:-apple}"
p() { echo "#### $*"; timeout 20 "$D/pbwire" "$S" "$@" 2>&1 | sed -n "/^== $1\$/,\$p"; }
p set-data-flags entry=e:public.utf8-plain-text generation=g:0
p set-data-flags entry=e:public.utf8-plain-text
p set-data-flags entry=e:no.such generation=g:0
p set-data-flags generation=g:0
p set-data-flags entry=e:public.utf8-plain-text generation=g:0 dataflags=u:5 then refresh-cache change=u:0 includeAvailableData=b:0
p set-data-flags entry=e:public.utf8-plain-text generation=g:0 then get-counts
p get-is-excluded-from-history generation=g:0
p get-paste-source generation=g:0
p restrict-extension generation=g:0 url=s:file:///tmp/x
p restrict-extension generation=g:0 entry=e:public.utf8-plain-text url=s:file:///tmp/x
p restrict-extension-process generation=g:0 pid=i:1
p detect-patterns generation=g:0 entry=e:public.utf8-plain-text locale-identifier=s:en_US
p detect-values generation=g:0 entry=e:public.utf8-plain-text
p resolve-pboard-promises generation=g:0
p resolve-all-promises generation=g:0
p unique-promise-file generation=g:0 url=s:/tmp/x.txt
