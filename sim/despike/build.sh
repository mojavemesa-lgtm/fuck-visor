#!/bin/bash
# host build of the NEW decoder code (sim/fm_cvbs_demod_fix32.c, the one the goggles daemon links) + replay harness. Output: replay_ds
# usage: ./replay_ds ds=0|1 pp=0 dump.bin ...   (same TSV as sim/branch_analg3n/replay_ag; pp=0 only: post-filter not ported)
cd "$(dirname "$0")" && gcc -O2 -Wall -DAG_PROBE -o replay_ds replay_ds.c ../fm_cvbs_demod_fix32.c ../branch_analg3n/analg3n_pp.c -lm
