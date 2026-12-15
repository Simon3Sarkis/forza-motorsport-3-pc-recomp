#!/bin/sh
# Usage: RD_* env vars set; tools/rd/rdrun.sh <script.py> <log file the script writes>
# Retries up to 6 times when replay ends with VK_ERROR_DEVICE_LOST (AMD iGPU captures do that often).
for t in 1 2 3 4 5 6; do
  timeout 1200 "/c/Program Files/RenderDoc/qrenderdoc.exe" --python "$1" > /dev/null 2>&1
  if ! grep -q "DEVICE_LOST" "$2" 2>/dev/null; then exit 0; fi
  echo "device lost, retry $t" >&2
done
exit 1
