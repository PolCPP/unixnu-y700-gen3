# TWRP only. Writes the prepared partition table to sda after checking everything; restores the old one if verification fails.
# usage: repartition.py check | write
import os,subprocess,sys,hashlib
A=os.path.expanduser('~/Library/Android/sdk/platform-tools/adb'); L=os.path.expanduser('~/unixnu-tb321fu/layout2'); S=os.environ['TB321FU_SERIAL']
H=dict(new_primary='8975843a6a85d52c2416d3098faf50c0708a2f6fa2995e66f5bb610790086067',new_backup='457af3fbeaa6e2fd75060c9e5d11a32bf9e6677259d8aae66837c0cfcf0fe4c8',
 old_primary='b06d1277a4ddde51d54a400bf06d22dd4e07039263f498bf4e9655c7a9ae6931',old_backup='0dbe571bb08a98c224297f07beccebda4e1907e9f4b9e006d90c88217fc20534')
def sh(c,ok=True):
    r=subprocess.run([A,'-s',S,'shell',c],capture_output=True,text=True)
    if ok and r.returncode: sys.exit(f'FAILED: {c}\n{r.stdout}{r.stderr}')
    return r.stdout.strip()
def tab():
    p=sh('dd if=/dev/block/sda bs=4096 count=6 2>/dev/null | sha256sum').split()[0]; b=sh('dd if=/dev/block/sda bs=4096 skip=60884987 count=5 2>/dev/null | sha256sum').split()[0]; return p,b
def write(k):
    sh(f'dd if=/tmp/{k}_primary.bin of=/dev/block/sda bs=4096 seek=0 count=6 conv=notrunc,fsync && dd if=/tmp/{k}_backup.bin of=/dev/block/sda bs=4096 seek=60884987 count=5 conv=notrunc,fsync && sync')
for k,h in H.items(): assert hashlib.sha256(open(f'{L}/{k}.bin','rb').read()).hexdigest()==h,k
st=subprocess.run([A,'-s',S,'get-state'],capture_output=True,text=True).stdout.strip(); assert st=='recovery',st
assert sh('id -u')=='0'; assert sh('getprop ro.boot.serialno')==S
assert sh('blockdev --getsize64 /dev/block/sda')==str(60884992*4096),sh('blockdev --getsize64 /dev/block/sda')
assert sh('readlink -f /dev/block/by-name/userdata')=='/dev/block/sda16'
t=tab(); print('table on tablet:', 'one-game split not made yet' if t==(H['old_primary'],H['old_backup']) else 'one-game split' if t==(H['new_primary'],H['new_backup']) else t)
print('mounted from this disk:',sh('mount | grep -E "sda1[678]|/data|dm-" || true') or 'nothing')
for k in H:
    subprocess.run([A,'-s',S,'push',f'{L}/{k}.bin',f'/tmp/{k}.bin'],check=True,capture_output=True); assert sh(f'sha256sum /tmp/{k}.bin').split()[0]==H[k]
print('all checks passed')
if sys.argv[1]=='write':
    assert t==(H['old_primary'],H['old_backup']),'table is not the original; stopping'
    sh('umount /sdcard; umount /data/media; umount /data; true')
    write('new')
    if tab()!=(H['new_primary'],H['new_backup']):
        write('old'); sys.exit('verification failed, old table written back: '+str(tab()==(H['old_primary'],H['old_backup'])))
    print('new partition table written and read back correctly')
