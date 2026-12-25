echo;echo; pgrep -c qemu-system; cd ~/claudetest; O=~/LiberNT-claude/output-Clang-amd64-debug; for f in dll/win32/lntweb/lntweb.dll base/applications/iexplore/iexplore.exe; do MTOOLS_SKIP_CHECK=1 mcopy -o -i webnew.img@@1M $O/$f ::/ && echo copied; done
cat > /tmp/con.html <<'H'
<!DOCTYPE html><title>Fields</title><style>div{margin:8px 0}.d{background:#202124;color:#eee;padding:10px}.p{border:0;border-radius:18px;height:36px;padding:0 16px;background:#303134;color:#fff}</style>
<div>Plain: <input value="text"> <input type=submit value="Submit"> <button>Button</button> <input type=button value="Off" disabled> <input value="off" disabled> <input placeholder="Hint"> <select><option>One</select> <input type=checkbox checked> <input type=radio></div>
<div class=d>Dark: <input class=p value="white on dark" size=30> <input class=p placeholder="hint on dark"> <button class=p>Search</button> <input class=p type=submit value="Go"> <input type=checkbox> <select class=p><option>One</select></div>
<div class=d><textarea style="background:#303134;color:#fff;border:0" rows=2>area text</textarea> <input style="background:transparent;color:#fff;border:1px solid #888" value="clear"></div>
<div><input style="background:#fff" onfocus="this.style.background='#ffd';this.style.color='#c00'" value="click to change"></div>
H
pgrep -f slow.py >/dev/null || setsid nohup python3 ~/claudetest2/slow.py > /tmp/slow.log 2>&1 & sleep .5
