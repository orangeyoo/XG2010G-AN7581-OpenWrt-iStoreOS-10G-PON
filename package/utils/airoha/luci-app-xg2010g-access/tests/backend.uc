import { data as fsdata } from 'fs';
import { data as ucidata } from 'uci';
function check(ok,what) {if(!ok)die(`FAIL: ${what}\n`);print(`PASS: ${what}\n`);}
let api=controller['xg2010g.access'];
let initial=json(sprintf('%J',ucidata.packages));
let base={uplink:'lan1',management_port:'lan2',internet_mode:'dhcp',internet_vid:'100',internet_pcp:'3',iptv_mode:'bridge',iptv_port:'lan3',iptv_vid:'200',iptv_pcp:'4'};
function reset() {
 ucidata.packages=json(sprintf('%J',initial));ucidata.fail_commit='';ucidata.fail_write=false;ucidata.commits=[];
 fsdata.files={};fsdata.dirs={};fsdata.modes={};fsdata.fail_path='';
 for(let pkg in ['network','firewall','dhcp','igmpproxy','xg2010g_access'])fsdata.files['/etc/config/'+pkg]=sprintf('%J',ucidata.packages[pkg]);
 for(let p in ['lan1','lan2','lan3'])fsdata.dirs['/sys/class/net/'+p]=true;
 for(let p in ['bridge','8021q'])fsdata.dirs['/sys/module/'+p]=true;
}
function invoke(method,values){return api[method].call({args:{values:values||base}});}
reset();let before=fsdata.files['/etc/config/network'];
let bad=json(sprintf('%J',base));bad.uplink='pon';
let result=invoke('save',bad);check(!result.success&&length(ucidata.commits)==0,'PON block causes no persistent writes');
reset();result=invoke('save');
check(result.success&&result.pending_reboot&&result.phase=='saved-pending-reboot','full persistent transaction explicitly awaits reboot');
check(ucidata.packages.network.xr_iptv_vlan['.type']=='bridge-vlan','controller writes real bridge-vlan section');
check(ucidata.packages.network.brlan.ports[0]=='lan2'&&length(ucidata.packages.network.brlan.ports)==1,'controller retains selected management port');
check(fsdata.modes['/etc/xg2010g-access-backup']==448&&fsdata.modes['/etc/xg2010g-access-backup/previous.json']==384,'backup and journal root-only permissions');
check(fsdata.files['/etc/xg2010g-access-backup/pending.json']==null,'successful transaction clears pending journal');
let reread=invoke('settings');check(reread.config.uplink=='lan1'&&reread.config.ppp_password=='','settings are persisted and password is write-only');
result=invoke('save');check(result.success,'repeated save handles owned ports after split');
result=invoke('rollback');check(result.success&&result.pending_reboot,'explicit backup restoration awaits reboot');
reset();ucidata.fail_commit='firewall';result=invoke('save');
check(!result.success&&result.rollback_ok&&result.phase=='rolled-back','late package commit failure returns explicit rollback result');
check(fsdata.files['/etc/config/network']==before,'commit failure restores original network bytes');
reset();fsdata.fail_path='/etc/xg2010g-access-backup/previous.json.xr-new';result=invoke('save');
check(!result.success&&length(ucidata.commits)==0,'backup failure prevents all UCI commits');
reset();fsdata.dirs['/var/lock/xg2010g-access']=true;result=invoke('save');
check(!result.success&&length(ucidata.commits)==0,'parallel transaction lock rejects without writes');
reset();let saved={};for(let pkg in ['network','firewall','dhcp','igmpproxy','xg2010g_access'])saved[pkg]=fsdata.files['/etc/config/'+pkg];
fsdata.files['/etc/xg2010g-access-backup/pending.json']=sprintf('%J',saved);fsdata.files['/etc/config/network']='interrupted-partial';
bad=json(sprintf('%J',base));bad.uplink='pon';result=invoke('save',bad);
check(!result.success&&fsdata.files['/etc/config/network']==before,'interrupted transaction journal recovers before processing new request');
reset();fsdata.files['/etc/xg2010g-access-backup/pending.json']='{bad';result=invoke('save');
check(!result.success&&length(ucidata.commits)==0,'malformed recovery journal fails closed');
reset();result=invoke('status');check(!result.capabilities.pon&&!result.capabilities.multicast_gem&&!result.capabilities.hardware_verified,'runtime status never invents optical or GEM capability');
print('Access controller transaction tests passed\n');
