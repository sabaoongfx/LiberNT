echo;echo; cd ~/LiberNT-claude; W=/mnt/c/Users/Alex/Documents/code/LiberNT-browser
for f in dll/win32/lntweb/{control.cpp,lntwebp.h,container.cpp,view.cpp,pagestyle.h}; do sed 's/\r$//' $W/$f > /tmp/sy; cmp -s /tmp/sy $f || cp /tmp/sy $f; done
CCACHE_DISABLE=1 timeout 500 ninja -j3 -C output-Clang-amd64-debug lntweb > ~/lw.log 2>&1; echo "lntweb $?"; grep -E -A5 "error:|warning:" ~/lw.log | head -40
