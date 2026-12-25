echo;echo; cd ~/LiberNT-claude; W=/mnt/c/Users/Alex/Documents/code/LiberNT-browser
for f in modules/rostests/apitests/mshtml/{DocumentOle.c,testlist.c}; do sed 's/\r$//' $W/$f > $f; done
CCACHE_DISABLE=1 timeout 250 ninja -j3 -C output-Clang-amd64-debug mshtml_apitest > ~/mb.log 2>&1; echo "test build $?"; grep -A4 "error:\|warning:" ~/mb.log | head -20
mkdir -p /mnt/c/Users/Alex/AppData/Local/Temp/w11; cp output-Clang-amd64-debug/modules/rostests/apitests/mshtml/mshtml_apitest.exe /mnt/c/Users/Alex/AppData/Local/Temp/w11/
