import { plan } from 'xg2010g.access_core';
function check(ok,what) { if (!ok) die(`FAIL: ${what}\n`);print(`PASS: ${what}\n`); }
function clone(o) { return json(sprintf('%J',o)); }
let caps={ports:{lan1:true,lan2:true,lan3:true},bridge:true,vlan:true,pppoe:true,ipv6:true,igmpproxy:true,proxy_enabled:true,mroute:true};
let model={network:{lan:{'.type':'interface',proto:'static',device:'br-lan',ipaddr:'192.168.1.1',netmask:'255.255.255.0'},brlan:{'.type':'device',name:'br-lan',type:'bridge',ports:['lan1','lan2','lan3']}},firewall:{lan:{'.type':'zone',name:'lan',network:['lan']}},dhcp:{},igmpproxy:{},owned_ports:{},password:'',proxy_nonowned:false};
let base={uplink:'lan1',management_port:'lan2',internet_mode:'dhcp',internet_vid:'100',internet_pcp:'3',iptv_mode:'bridge',iptv_port:'lan3',iptv_vid:'200',iptv_pcp:'4'};
let p=plan(base,model,caps);
check(p.success,'explicit copper Internet plus IPTV plan');
check(p.network.xr_inet_tag.vid=='100' && p.network.xr_inet_tag.egress_qos_mapping[0]=='0:3','operator VLAN and PCP become native 8021q settings');
check(p.network.xr_iptv_vlan['.type']=='bridge-vlan' && p.network.xr_iptv.ports[1]=='lan3','IPTV creates real bridge-vlan and dedicated set-top-box port');
check(length(p.remaining)==1 && p.remaining[0]=='lan2','management port preserved');
for (let pair in [['uplink','pon'],['uplink','lan4'],['iptv_port','lan2'],['iptv_vid','100'],['internet_vid','4095'],['internet_pcp','8'],['path','/etc/shadow'],['command','reboot']]) {
 let x=clone(base);x[pair[0]]=pair[1];check(!plan(x,model,caps).success,`reject ${pair[0]}=${pair[1]}`);
}
let conflict=clone(model);conflict.network.other={'.type':'interface',device:'lan1.300'};
check(!plan(base,conflict,caps).success,'existing interface port conflict rejected');
conflict=clone(model);conflict.network.vlan={'.type':'bridge-vlan',device:'br-lan',vlan:'10'};
check(!plan(base,conflict,caps).success,'existing management VLAN rewrite refused');
let x=clone(base);x.internet_mode='bridge';x.internet_port='lan3';x.iptv_mode='off';
check(plan(x,model,caps).success,'Internet bridge uses real isolated bridge');
x=clone(base);x.internet_mode='pppoe';x.ppp_user='operator-user';x.ppp_password='fixture-only';
check(plan(x,model,caps).network.xr_wan.password=='fixture-only','PPPoE configured in network, not OMCI');
x.ppp_password='';let m=clone(model);m.password='kept-fixture';
check(plan(x,m,caps).network.xr_wan.password=='kept-fixture','empty PPP password keeps saved secret');
x=clone(base);x.iptv_mode='proxy';x.iptv_address='192.168.8.1';x.iptv_sources='10.0.0.0/8';
p=plan(x,model,caps);check(p.success && p.igmpproxy.xr_up.network=='xr_iptv_up' && p.dhcp.xr_iptv.interface=='xr_iptv_down','real IGMP proxy UCI and dedicated DHCP downstream');
let missing=clone(caps);missing.igmpproxy=false;check(!plan(x,model,missing).success,'missing IGMP binary blocks routed multicast');
x.iptv_sources='0.0.0.0/0';check(!plan(x,model,caps).success,'catch-all multicast source denied');
print('Access plan tests passed\n');

x=clone(base);x.iptv_mode='proxy';x.iptv_address='192.168.8.1';x.iptv_sources='10.0.0.0/8';
for(let fixture in [
 {ipaddr:'192.168.1.1',netmask:'255.255.0.0'},
 {ipaddr:'192.168.1.1/16'},
 {ipaddr:'192.168.8.129/25'},
 {ipaddr:['192.168.1.1/24','192.168.8.129/25']},
 {ipaddr:'192.168.1.1',netmask:'255.0.255.0'},
 {ipaddr:'192.168.1.1'},
 {ipaddr:'192.168.1.1/33'},
 {ipaddr:'192.168.1.1/24',netmask:'255.255.0.0'}
]) {
 let existing=clone(model); delete existing.network.lan.netmask;
 for(let k,v in fixture) existing.network.lan[k]=v;
 check(!plan(x,existing,caps).success,'reject overlapping or indeterminate management network '+sprintf('%J',fixture));
}
let separate=clone(model);separate.network.lan.ipaddr='192.168.1.129/25';delete separate.network.lan.netmask;
check(plan(x,separate,caps).success,'accept disjoint /25 with explicit prefix');
