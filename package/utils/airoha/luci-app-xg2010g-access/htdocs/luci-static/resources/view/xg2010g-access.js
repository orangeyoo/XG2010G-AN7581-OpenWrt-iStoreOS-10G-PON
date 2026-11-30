'use strict';
'require view';
'require rpc';
'require ui';
function call(method, params) {
 var fn=rpc.declare({object:'xg2010g.access',method:method,params:params||[],reject:true});
 return function() {return fn.apply(null,arguments).then(function(r){if(!r||r.success!==true)throw new Error(r&&r.error||'Backend did not acknowledge operation');return r;});};
}
var read=call('settings'),state=call('status'),validate=call('validate',['values']),save=call('save',['values']),rollback=call('rollback');
return view.extend({
 load:function(){return Promise.all([read(),state()]);},
 render:function(data){
  var c=data[0].config,nodes={},output=E('pre',{},JSON.stringify(data[1],null,2));
  function input(key,label,options){
   var node=options?E('select',{'class':'cbi-input-select'},options.map(function(v){return E('option',{value:v[0],selected:c[key]===v[0]?true:null},v[1]);})):E('input',{type:key==='ppp_password'?'password':'text','class':'cbi-input-text',autocomplete:'off',value:key==='ppp_password'?'':c[key]||''});
   nodes[key]=node;return E('div',{'class':'cbi-value'},[E('label',{'class':'cbi-value-title'},label),E('div',{'class':'cbi-value-field'},node)]);
  }
  var ports=[['','请选择 / Select'],['lan1','lan1 (source-derived, jack unverified)'],['lan2','lan2 (source-derived, jack unverified)'],['lan3','lan3 (source-derived, jack unverified)']];
  function values(){var v={};Object.keys(nodes).forEach(function(k){v[k]=nodes[k].value;});return v;}
  function result(r){output.textContent=JSON.stringify(r,null,2);nodes.ppp_password.value='';}
  function error(e){output.textContent=e.message;ui.addNotification(null,E('p',{},e.message),'error');}
  function action(fn,confirm){return function(ev){ev.preventDefault();if(confirm&&!window.confirm(confirm))return;ev.target.disabled=true;return fn().then(result).catch(error).finally(function(){ev.target.disabled=false;});};}
  return E('div',{},[E('h2',{},_('中国家庭互联网与 IPTV / Operator-defined home access')),
   E('p',{'class':'alert-message warning'},_('未上机：PON 光前端/逐机校准/安全发光未验证，PON上联、多播GEM、LOID/OAM和模式切换均阻断。仅提供显式铜口上联，不提供未证实的lan4。不是统一省份/VLAN/LOID模板；参数向运营商索取。')),
   E('p',{},_('保存仅事务式持久化 network/firewall/dhcp/igmpproxy，不热重载、不自动重启，不代表互联网/IPTV可用。备份含凭据，限root可读。至少保留一个当前br-lan管理口；切勿从将拆出的口执行应用。重启前由管理员核对接口和救援路径。')),
   input('uplink',_('铜口上联 / Copper uplink'),ports),input('management_port',_('保留管理口 / Retained management port'),ports),
   input('internet_mode',_('Internet mode'),[['dhcp','DHCP/IPoE routed'],['pppoe','PPPoE routed'],['bridge','Bridge to dedicated port'],['off','Off']]),
   input('internet_port',_('Internet bridge downstream port (bridge only)'),ports),input('internet_vid',_('Internet VLAN (0 = untagged)')),input('internet_pcp',_('Internet PCP 0–7 (tagged only)')),
   input('ppp_user',_('PPPoE username')),input('ppp_password',_('PPPoE password — blank keeps existing')),input('ipv6',_('Request IPv6'),[['0','Off'],['1','DHCPv6 (backend required)']]),
   input('iptv_mode',_('IPTV mode'),[['off','Off'],['bridge','Dedicated L2 bridge / bridge-vlan'],['proxy','IPv4 IGMP proxy (optional backend required)']]),
   input('iptv_port',_('Dedicated set-top-box port'),ports),input('iptv_vid',_('IPTV operator VLAN (distinct tagged VLAN when shared)')),input('iptv_pcp',_('IPTV PCP 0–7')),
   input('iptv_address',_('Proxy downstream 192.168.N.1/24 (not existing LAN)')),input('iptv_sources',_('Operator multicast source CIDRs, space separated (no /0)')),
   input('iptv_vendorid',_('IPTV DHCP vendor class (operator supplied)')),input('iptv_clientid',_('IPTV DHCP client ID (operator supplied)')),
   input('iptv_unicast',_('Allow set-top-box unicast to IPTV upstream'),[['0','No'],['1','Explicit upstream-only NAT/forward']]),
   input('takeover_proxy',_('Replace existing IGMP proxy configuration (backed up)'),[['0','No'],['1','Explicit consent']]),
   E('p',{},_('IPv4 IGMP proxy requires igmpproxy and kernel multicast routing; MLD/IPv6 IPTV and special DHCP/802.1X/LOID operator authentication are not implemented. Raw OMCI MIB is a debug view, not this wizard.')),
   E('button',{'class':'btn',click:action(function(){return validate(values());})},_('Preflight only')), ' ',
   E('button',{'class':'btn cbi-button-positive',click:action(function(){return save(values());},_('Persist configuration and split the selected ports? No live reload. Apply/reboot only after checking the retained management connection.'))},_('Backup and save (pending reboot)')), ' ',
   E('button',{'class':'btn cbi-button-negative',click:action(function(){return rollback();},_('Restore all five configuration packages from the last protected backup? Later edits in those packages will also be replaced. No live reload.'))},_('Restore last backup (pending reboot)')),
   E('h3',{},_('Capabilities / last operation')),output]);
 },handleSaveApply:null,handleSave:null,handleReset:null
});
