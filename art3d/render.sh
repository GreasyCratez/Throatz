#!/bin/sh
# every picture of the mouth, three Blenders side by side; then the strips:  sh art3d/render.sh && python art3d/finish.py
cd "$(dirname "$0")/.." || exit 1
B=${BLENDER:-$(ls -d "/c/Program Files/Blender Foundation/"*/blender.exe | tail -1)}
"$B" -b -P art3d/mouth.py -- --set live --only 0,3,6,9 > art3d/work/a.log 2>&1 &
"$B" -b -P art3d/mouth.py -- --set live --only 1,4,7,10 > art3d/work/b.log 2>&1 &
"$B" -b -P art3d/mouth.py -- --set live --only 2,5,8,11 > art3d/work/c.log 2>&1 &
"$B" -b -P art3d/mouth.py -- --set bent > art3d/work/d.log 2>&1 &
wait
