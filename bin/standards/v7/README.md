# v7 - colour fix (2026-12-11), previous standard
Same as v8 without the full-field window change: daemon = `bin/standards/v8/src/daemon-v2.6-to-v7.patch` on top of the v2.6 source; CP hook, AP hook and receiver script are byte-identical to v8. Hashes in MD5SUMS; build steps in `../v8/README.md` (leave out `daemon-v7-to-v8.patch`). Bottom strip of about 11.7 lines is garbage in v7; v8 fixes it.
