#!/bin/sh
# Usage: tools/rd/se_try.sh <name> <python edit expression on string s>   (run from work/rdc/rd3)
# Applies the edit to se0/orig.spvasm, assembles it, replays draw 1881 four times with it and counts how
# many pixels differ between replays (the NVIDIA lane-0 nondeterminism).
n=$1; shift
python -c "
import re,sys
s=open('se0/orig.spvasm').read()
$1
open('se_$n.spvasm','w',newline='\n').write(s)"
../../spvbuild/tools/spirv-as.exe --target-env vulkan1.2 se_$n.spvasm -o se_$n.spv || exit 1
../../spvbuild/tools/spirv-val.exe --target-env vulkan1.2 --scalar-block-layout se_$n.spv || echo "VAL FAILED"
RD_IN="$PWD/frame_capture.rdc" RD_OUT="$PWD/se_$n" RD_EVENT=${RD_EVENT:-1881} RD_TEX=0 RD_N=4 RD_SPV="$PWD/se_$n.spv" timeout 900 "/c/Program Files/RenderDoc/qrenderdoc.exe" --python "../../../tools/rd/shaderedit.py" >/dev/null 2>&1
grep -E "build|Error|Traceback" se_$n/shaderedit.txt | head -3
python -c "
from PIL import Image
im=[Image.open('se_$n/%d.png'%i).convert('RGB').tobytes() for i in range(4)]
r=[sum(1 for k in range(0,len(im[0]),3) if im[0][k:k+3]!=im[i][k:k+3]) for i in range(1,4)]
print('$n differing pixels vs replay 0:', r)"
