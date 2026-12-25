echo $$ > /tmp/live.pid
cd ~/claudetest; export MTOOLS_SKIP_CHECK=1
printf '@echo off\r\nstart "" %%~d0\\iexplore.exe\r\n' > /tmp/l.cmd; cp webnew.img live.img; mcopy -o -i live.img@@1M /tmp/l.cmd ::/launcher.cmd
for try in 1 2 3 4 5 6; do
  cp /usr/share/OVMF/OVMF_VARS_4M.fd live-vars.fd; rm -f live.log qmp.sock; s=$SECONDS
  qemu-system-x86_64 -name "LiberNT browser" -machine q35 -accel kvm -cpu host -smp 4 -m 3072 \
    -drive if=pflash,format=raw,readonly=on,file=code.fd -drive if=pflash,format=raw,file=live-vars.fd \
    -drive if=none,id=sys,format=raw,snapshot=on,file=$HOME/claudetest2/caret.img -device ide-hd,drive=sys,bus=ide.0,bootindex=1 \
    -drive if=none,id=pay,format=raw,file=live.img -device ide-hd,drive=pay,bus=ide.1 \
    -smbios type=11,value=libernt.applaunch -netdev user,id=n0 -device e1000e,netdev=n0 -device qemu-xhci -device usb-tablet \
    -display gtk -serial file:live.log -monitor none -qmp unix:qmp.sock,server=on,wait=off &
  q=$!
  while kill -0 $q 2>/dev/null; do sleep 2; t=$((SECONDS-s)); grep -a -q APPLAUNCH_DONE live.log && { echo "READY try $try after ${t}s"; wait $q; echo "VM closed"; exit; }
    [ $t -gt 45 ] && [ $(stat -c %s live.log) -lt 1000 ] && break; [ $t -gt 180 ] && break; done
  echo "try $try failed after ${t}s"; kill $q 2>/dev/null; wait $q 2>/dev/null
done
