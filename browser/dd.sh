echo;echo; cd ~/LiberNT-claude; W=/mnt/c/Users/Alex/Documents/code/LiberNT-browser
for f in $(cd $W/base/applications/iexplore; ls *.c *.h *.cpp *.rc CMakeLists.txt lang/en-US.rc); do sed 's/\r$//' $W/base/applications/iexplore/$f > /tmp/sy; cmp -s /tmp/sy base/applications/iexplore/$f || cp /tmp/sy base/applications/iexplore/$f; done
for f in test.c start-test.c CMakeLists.txt; do sed "s/\r$//" $W/submodules/host-tests/iexplore/$f > /tmp/sy; cmp -s /tmp/sy submodules/host-tests/iexplore/$f || cp /tmp/sy submodules/host-tests/iexplore/$f; done
sed "s/\r$//" $W/sdk/include/libernt/lntweb.h > /tmp/sy; cmp -s /tmp/sy sdk/include/libernt/lntweb.h || cp /tmp/sy sdk/include/libernt/lntweb.h
ninja -C ~/hosttests-browser iexplore_browser iexplore_start > /tmp/v3.log 2>&1 || grep -A3 "error\|warning" /tmp/v3.log | head -20; ctest --test-dir ~/hosttests-browser -R iexplore --output-on-failure 2>&1 | grep -E "Passed|Failed|test.c:" 
cp $W/base/shell/shellframe/res/icons/{ic_fluent_star_16_filled.svg,SOURCE.txt} base/shell/shellframe/res/icons/; touch base/shell/shellframe/CMakeLists.txt
cd ~/LiberNT-claude; CCACHE_DISABLE=1 ninja -j3 -C output-Clang-amd64-debug iexplore > ~/di.log 2>&1; echo "iexplore $?"; grep -E -A5 "error:|warning:|undefined" ~/di.log | head -${N:-50}
