#!/bin/bash
# Builds p9_apitest.exe (x64) from the p9-win11-run worktree, reusing output-Clang-amd64-debug's flags and libraries
set -e
B=/home/reddragon/Documents/code/libernt/output-Clang-amd64-debug
SRC=/home/reddragon/Documents/code/libernt
WT=$SCRATCH/wt-run
OUT=$SCRATCH/p9build
CMDS=$SCRATCH/u32cmds.txt
cd $B
CC=$(grep -m1 'user32_apitest.dir/LayeredWindowAlpha.c.obj' $CMDS | grep ' -c ' | sed 's/ -MD -MT .*$//' | sed "s#-I$SRC/modules#-I$WT/modules#g; s#-I$SRC/sdk#-I$WT/sdk#g")
OBJS=""
for f in $WT/modules/rostests/apitests/user32/FrameChangeUpdateRegion.c $WT/modules/rostests/apitests/user32/LayeredNoAttributes.c $WT/modules/rostests/apitests/user32/NoActivateWindowPos.c $OUT/testlist.c; do
  o=$OUT/$(basename $f .c).obj
  eval "$CC -c $f -o $o"
  OBJS="$OBJS $o"
done
LINK=$(grep 'user32_apitest.dir/' $CMDS | grep -v ' -c ' | grep -v windres | head -1 | sed 's/^: && //; s/ && :$//')
LINK=$(echo "$LINK" | sed "s# [^ ]*user32_apitest\.dir/[^ ]*\.obj##g; s#-o modules/rostests/apitests/user32/user32_apitest.exe#-o $OUT/p9_apitest.exe $OBJS#; s#-Wl,--pdb=[^ ]*#-Wl,--pdb=$OUT/p9_apitest.pdb#")
eval "$LINK"
