echo;echo; set -- one ~/LiberNT-claude/output-Clang-amd64-debug/dll/win32/lntweb/lntweb.dll; cd ~/claudetest2; export MTOOLS_SKIP_CHECK=1; B=~/LiberNT-claude/output-Clang-amd64-debug; V=$1
cp ../claudetest/webnew.img ms.img; mdel -i ms.img@@1M ::/lntweb.dll ::/iexplore.exe; mcopy -o -i ms.img@@1M $B/modules/rostests/apitests/mshtml/mshtml_apitest.exe ::/
mcopy -o -i ms.img@@1M $2 ::/lntweb.dll
{ printf '@echo off\r\ncd /d %%~d0\\\r\nmd r\r\n'; for t in DocumentFieldFocus; do printf 'mshtml_apitest.exe %s > r\\%s.txt 2>&1\r\n' $t $t; done; printf 'echo done > r\\zz.txt\r\nshutdown /s /t 0\r\n'; } > /tmp/ms.cmd; mcopy -o -i ms.img@@1M /tmp/ms.cmd ::/launcher.cmd; cp ms.img ms0.img
for try in 1 2 3; do cp ms0.img ms.img; cp /usr/share/OVMF/OVMF_VARS_4M.fd ms-vars.fd; rm -f ms.log; s=$SECONDS
qemu-system-x86_64 -name mstest -machine q35 -accel kvm -cpu host -smp 3 -m 1536 -drive if=pflash,format=raw,readonly=on,file=code.fd -drive if=pflash,format=raw,file=ms-vars.fd -drive if=none,id=sys,format=raw,snapshot=on,file=caret.img -device ide-hd,drive=sys,bus=ide.0,bootindex=1 -drive if=none,id=pay,format=raw,file=ms.img -device ide-hd,drive=pay,bus=ide.1 -smbios type=11,value=libernt.applaunch -nic none -display none -serial file:ms.log -monitor none & q=$!
while kill -0 $q 2>/dev/null; do sleep 1; t=$((SECONDS-s)); grep -aq "Entering sleep state S5" ms.log && { sleep 1; break; }; [ $t -gt 20 ] && [ $(stat -c %s ms.log) -lt 1000 ] && break; [ $t -gt 80 ] && break; done; kill $q 2>/dev/null; wait $q 2>/dev/null
echo "$V try $try after $((SECONDS-s))s"; n=$(mdir -b -i ms.img@@1M ::/r 2>/dev/null | wc -l); [ $n -gt 0 ] && break; done
rm -rf /tmp/ms-$V; mkdir /tmp/ms-$V; mcopy -n -i ms.img@@1M '::/r/*' /tmp/ms-$V/ </dev/null; ls /tmp/ms-$V | wc -l; ls /tmp/ms-$V/zz.txt 2>&1 | tail -1
grep -ah "tests executed" /tmp/ms-$V/*.txt | tr -d '\r' | sed 's/ (0 marked as todo,/ (/' | grep -v "( 0 failures), 0 skipped" 
echo;echo; tr -d "\r" < /tmp/ms-one/DocumentFieldFocus.txt | grep -v "^$" | tail -20
