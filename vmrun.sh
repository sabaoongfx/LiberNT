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
    printf 'set T=%%SystemRoot%%\\bin\\%s\r\nif not exist %%T%% set T=%%D%%\\%s\r\n%%T%% %s > %%D%%\\%s.log 2>&1\r\n' $e $e $t $t
  done
  printf 'echo done > %%D%%\\done.txt\r\nshutdown /s /t 0\r\n'
} > launcher.cmd
truncate -s 65M payload.img; printf 'start=2048, type=e\n' | /usr/sbin/sfdisk -q payload.img
/usr/sbin/mkfs.vfat -n PAYLOAD --offset 2048 payload.img 65536 >/dev/null
mcopy -i payload.img@@1M launcher.cmd "$S"/bin-$name/*.exe ::/
rm -f serial.log mon.sock
for try in 1 2 3 4 5 6 7 8; do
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
wait $q
rc=$?; echo "qemu exit=$rc (try $try)"
[ $rc = 139 ] || break
done
mkdir out; mcopy -n -i payload.img@@1M '::/*.log' '::/*.txt' out/ 2>/dev/null
rm -rf "$S/res-$name"; cp -r out "$S/res-$name"; cp serial.log "$S/res-$name/serial.log"
ls out; grep -h -E 'Test failed|tests executed' out/*.log | head -60
echo "serial: $(wc -l < serial.log) lines"; grep -a -n -i 'bugcheck\|\*\*\* STOP\|Assertion' serial.log | head
