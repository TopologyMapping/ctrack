ctrack
======

C implementation of DTRACK

CTrack uses Scamper for remapping. To install Scamper follow the instructions on https://www.caida.org/catalog/software/scamper/.
Also, install the parser to convert Scamper JSON format to DTrack on ```parser_scamper``` folder.

TODO
----

1. Move general commits from `netem` to `master`
2. Rebase `netem` off `master`, squash commits
3. Rebase `netem-round-robin` off `netem`
4. Move commits from `netem-signals` to a new branch off `master`
