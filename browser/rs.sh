echo;echo; cd ~/LiberNT-claude; W=/mnt/c/Users/Alex/Documents/code/LiberNT-browser
for f in dll/win32/lntweb/{scrollboxes.h,lntwebp.h,view.cpp,script.cpp,bootstrap.js} submodules/host-tests/lntweb/{layout-test.cpp,test.c}; do sed 's/\r$//' $W/$f > /tmp/sy; cmp -s /tmp/sy $f || cp /tmp/sy $f; done
sed "s/\r$//" $W/sdk/lib/3rdparty/linkedom/linkedom.js > /tmp/sy; cmp -s /tmp/sy sdk/lib/3rdparty/linkedom/linkedom.js || cp /tmp/sy sdk/lib/3rdparty/linkedom/linkedom.js
ninja -k0 -j3 -C ~/hosttests-browser > /tmp/v2.log 2>&1 || grep -A3 "error" /tmp/v2.log | head -${L:-12}
ctest --test-dir ~/hosttests-browser -j2 -R "^lntweb.(${T:-script})" --output-on-failure 2>&1 | grep -E "^#|^line|failure|scroll|sizes|Passed|Failed|:[0-9]+:" | cut -c1-200 | sort -u | head -50
