# usage: vmrun.sh <scratchpad> <LiberNT.img> <name> <exe:test>...
S=$1 img=$2 name=$3; shift 3
# OVMF: Ubuntu path, else Arch/Manjaro path
code=/usr/share/OVMF/OVMF_CODE_4M.fd vars=/usr/share/OVMF/OVMF_VARS_4M.fd
[ -f $code ] || { code=/usr/share/edk2/x64/OVMF_CODE.4m.fd vars=/usr/share/edk2/x64/OVMF_VARS.4m.fd; }
[ -f $code ] && [ -f $vars ] || { echo "OVMF not found"; exit 2; }
d=${CITEST:-~/citest}; mkdir -p $d; cd $d || exit 2; rm -rf out payload.img
cp "$img" work.img; cp $code code.fd; cp $vars vars.fd
{
  printf '@echo off\r\nset D=%%~d0\r\n'
  for p in "$@"; do
    e=${p%%:*}; t=${p##*:}
    # Prefer the payload copy, so the test binaries do not depend on what the image carries.
    printf 'set T=%%D%%\\%s\r\nif not exist %%T%% set T=%%SystemRoot%%\\bin\\%s\r\n%%T%% %s > %%D%%\\%s.log 2>&1\r\n' $e $e $t $t
  done
  printf 'echo done > %%D%%\\done.txt\r\nshutdown /s /t 0\r\n'
} > launcher.cmd
truncate -s 65M payload.img; printf 'start=2048, type=e\n' | /usr/sbin/sfdisk -q payload.img
/usr/sbin/mkfs.vfat -n PAYLOAD --offset 2048 payload.img 65536 >/dev/null
mcopy -i payload.img@@1M launcher.cmd "$S"/bin-$name/*.exe ::/
rm -f serial.log mon.sock
rm -f hang-try*.log
for try in $(seq 1 ${VMRUN_TRIES:-12}); do
cp "$img" work.img; cp $vars vars.fd; rm -f serial.log mon.sock
timeout 900 qemu-system-x86_64 -machine q35 -accel kvm -cpu host -smp 4 -m 2048 \
  -drive if=pflash,format=raw,readonly=on,file=code.fd -drive if=pflash,format=raw,file=vars.fd \
  -drive if=none,id=sys,format=raw,file=work.img -device ide-hd,drive=sys,bus=ide.0,bootindex=1 \
  -drive if=none,id=pay,format=raw,file=payload.img -device ide-hd,drive=pay,bus=ide.1 \
  -smbios type=11,value=libernt.applaunch -nic none -display none \
  -serial file:serial.log -monitor none &
q=$!
sleep 180
if kill -0 $q 2>/dev/null && [ $(stat -c %s serial.log) -lt 1000 ]; then kill $q; wait $q; echo "try $try: firmware hang"; continue; fi
# Storage hang: storport timeouts on the system disk before the launcher has finished.
hung=0
while kill -0 $q 2>/dev/null; do
  if [ $(grep -a -c 'fdo.c:2273' serial.log) -ge 3 ] && ! grep -a -q APPLAUNCH_DONE serial.log; then hung=1; break; fi
  sleep 5
done
if [ $hung = 1 ]; then
  kill $q; wait $q; cp serial.log hang-try$try.log
  echo "try $try: storage hang ($(grep -a -c 'fdo.c:2273' serial.log) timeouts, $(grep -a -ci 'Failed to .*MFT' serial.log) MFT errors)"
  continue
fi
wait $q
rc=$?; echo "qemu exit=$rc (try $try)"
[ $rc = 139 ] || break
done
mkdir out; mcopy -n -i payload.img@@1M '::/*.log' '::/*.txt' out/ 2>/dev/null
rm -rf "$S/res-$name"; cp -r out "$S/res-$name"; cp serial.log "$S/res-$name/serial.log"; cp hang-try*.log "$S/res-$name/" 2>/dev/null || true
ls out; grep -h -E 'Test failed|tests executed' out/*.log | head -60
echo "serial: $(wc -l < serial.log) lines"; grep -a -n -i 'bugcheck\|\*\*\* STOP\|Assertion' serial.log | head
