echo;echo; cd ~/LiberNT-claude; W=/mnt/c/Users/Alex/Documents/code/LiberNT-browser
for f in submodules/host-tests/lntweb/layout-test.cpp submodules/host-tests/lntweb/field-test.cpp sdk/lib/3rdparty/litehtml/src/render_image.cpp dll/win32/lntweb/fieldbox.h dll/win32/lntweb/pagestyle.h; do sed 's/\r$//' $W/$f > /tmp/sy; cmp -s /tmp/sy $f || cp /tmp/sy $f; done
ninja -C ~/hosttests-browser lntweb_page lntweb_field > /tmp/lt.log 2>&1 || grep -A3 "error" /tmp/lt.log | head -20
ctest --test-dir ~/hosttests-browser -R "lntweb.layout|lntweb.field" --output-on-failure 2>&1 | grep -E "Passed|Failed|test.cpp|failures"
