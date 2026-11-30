'use strict';
/* audit-20261113-4e3279d2 A15/A18/A19: explicit operator input, not OMCI MIB. */
const ports = ['lan1', 'lan2', 'lan3'];
function fail(message) { return { success: false, error: message }; }
function has(list, item) { return index(list, item) >= 0; }
function number(value, min, max) {
 if (!match(`${value ?? ''}`, /^[0-9]+$/)) return null;
 let n = int(value); return n >= min && n <= max ? n : null;
}
function list(value) { return type(value) == 'array' ? value : value ? split(value, / +/) : []; }
function ipv4(value) {
 if (type(value)!='string') return null;
 let parts=split(value,'.'); if (length(parts)!=4) return null;
 let out=0;
 for (let part in parts) { let octet=number(part,0,255); if (octet==null) return null; out=out*256+octet; }
 return out;
}
function prefix(mask) {
 if (mask==null || mask=='') return null;
 if (match(`${mask}`,/^[0-9]+$/)) return number(mask,0,32);
 let value=ipv4(mask); if (value==null) return null;
 let bits=0,zero=false;
 for (let i=31;i>=0;i--) {
  let bit=(value >> i)&1;
  if (bit && zero) return null;
  if (bit) bits++; else zero=true;
 }
 return bits;
}
function network_range(address, mask) {
 if (type(address)!='string') return null;
 let parts=split(address,'/'); if (length(parts)>2) return null;
 let ip=ipv4(parts[0]), bits=prefix(length(parts)==2?parts[1]:mask);
 if (ip==null || bits==null) return null;
 if (length(parts)==2 && mask!=null && mask!='' && prefix(mask)!=bits) return null;
 let size=1; for (let i=bits;i<32;i++) size*=2;
 let start=int(ip/size)*size;
 return {start,end:start+size-1};
}
function section(type, values) { let out = { '.type': type }; for (let k,v in values) out[k] = v; return out; }
function qos(pcp) { let out = []; for (let i=0;i<8;i++) push(out, `${i}:${pcp}`); return out; }
function add_vlan(plan, id, uplink, vid, pcp) {
 if (!vid) return uplink;
 plan.network[id] = section('device', { name: id, type: '8021q', ifname: uplink, vid: `${vid}`, egress_qos_mapping: qos(pcp) });
 return id;
}
function add_bridge(plan, id, upstream, downstream) {
 plan.network[id] = section('device', { name: `br-${id}`, type: 'bridge', ports: [upstream,downstream], vlan_filtering: '1', igmp_snooping: '1' });
 plan.network[`${id}_vlan`] = section('bridge-vlan', { device: `br-${id}`, vlan: '1', local: '1', ports: [`${upstream}:u*`,`${downstream}:u*`] });
 plan.network[`${id}_if`] = section('interface', { proto: 'none', device: `br-${id}.1`, auto: '1' });
}
function zone(plan, id, network, masquerade) {
 plan.firewall[id] = section('zone', { name: id, network, input: 'REJECT', output: 'ACCEPT', forward: 'REJECT', masq: masquerade ? '1' : '0', mtu_fix: '1' });
}
function rule(plan, id, src, proto, port) {
 let opts={name:id,src,proto,target:'ACCEPT',family:'ipv4'}; if (port) opts.dest_port=port;
 plan.firewall[id]=section('rule',opts);
}

export function plan(values, model, caps) {
 const allowed = ['uplink','management_port','internet_mode','internet_port','internet_vid','internet_pcp','ppp_user','ppp_password','ipv6',
 'iptv_mode','iptv_port','iptv_vid','iptv_pcp','iptv_sources','iptv_address','iptv_vendorid','iptv_clientid','iptv_unicast','takeover_proxy'];
 if (type(values)!="object") return fail("Expected option object");
 for (let key,value in values) {
  if (!has(allowed,key) || type(value) != 'string') return fail('Unknown option or non-string value');
  if (length(value)>256) return fail("Invalid control bytes or option length");
  for (let i=0;i<length(value);i++) if (ord(value,i)<32 || ord(value,i)==127) return fail("Invalid control bytes or option length");
 }
 let c={}; for (let k in allowed) c[k]=values[k] ?? '';
 c.internet_mode=c.internet_mode || 'dhcp'; c.iptv_mode=c.iptv_mode || 'off';
 if (!has(ports,c.uplink)) return fail('PON optics/calibration and fourth-port mapping unverified: choose lan1/lan2/lan3 copper uplink');
 if (!caps.ports[c.uplink]) return fail('Selected copper uplink is absent at runtime');
 if (!has(ports,c.management_port) || !caps.ports[c.management_port] || c.management_port==c.uplink) return fail('Select a distinct retained management port');
 if (!has(['off','dhcp','pppoe','bridge'],c.internet_mode) || !has(['off','bridge','proxy'],c.iptv_mode)) return fail('Unsupported Internet/IPTV mode');
 if (c.internet_mode=='off' && c.iptv_mode=='off') return fail('Select at least one service');
 let iv=number(c.internet_vid || '0',0,4094), ip=number(c.internet_pcp || '0',0,7), tv=number(c.iptv_vid || '0',0,4094), tp=number(c.iptv_pcp || '0',0,7);
 if (iv==null || ip==null || tv==null || tp==null) return fail('VLAN must be 0 (untagged) or 1..4094; PCP 0..7');
 if ((!iv && ip) || (!tv && tp)) return fail('PCP requires tagged VLAN');
 if (c.iptv_clientid && (!match(c.iptv_clientid,/^[0-9a-fA-F]+$/) || length(c.iptv_clientid)%2)) return fail("DHCP client ID must contain an even number of hex digits");
 if (!caps.bridge || !caps.vlan) return fail('Kernel bridge/802.1Q capability unavailable');
 if (c.internet_mode!='off' && c.iptv_mode!='off' && (iv==tv || !tv)) return fail('Shared uplink needs a distinct tagged IPTV VLAN; no overlapping/untagged IPTV takeover');
 let used=[c.uplink];
 if (c.internet_mode=='bridge') push(used,c.internet_port);
 if (c.iptv_mode!='off') push(used,c.iptv_port);
 let seen={};
 for (let port in used) {
  if (!has(ports,port) || !caps.ports[port] || seen[port] || port==c.management_port) return fail('Upstream, service and management ports must be present and distinct');
  seen[port]=true;
 }
 let lan=model.network.lan, bridge=null, bridge_id=null;
 if (!lan || lan.proto!='static' || lan.device!='br-lan') return fail('Only an existing static br-lan management network is supported; no automatic migration');
 for (let id,s in model.network) if (s['.type']=='device' && s.name=='br-lan') { if (bridge) return fail('Ambiguous br-lan'); bridge=s;bridge_id=id; }
 if (!bridge || bridge.type!='bridge') return fail('Missing br-lan bridge');
 let before=list(bridge.ports);
 if (!has(before,c.management_port)) return fail('Management port is not in existing br-lan');
 if (length(before)<1 || length(filter(before,p=>!has(ports,p)))) return fail('Nonstandard bridge ports need manual configuration');
 for (let p in used) if (!has(before,p) && !model.owned_ports[p]) return fail('Selected port is not available in management bridge or this tool ownership');
 for (let id,s in model.network) {
  if (s.xr_access=='1') continue;
  if (s['.type']=='bridge-vlan' && s.device=='br-lan') return fail('Existing br-lan VLAN filtering is not automatically rewritten');
  if (id==bridge_id || id=='lan') continue;
  let refs=list(s.ports); if (s.device) push(refs,s.device); if (s.ifname) for (let ref in list(s.ifname)) push(refs,ref);
  for (let ref in refs) for (let p in used)
   if (ref==p || substr(ref,0,length(p)+1)==`${p}.` || substr(ref,0,length(p)+1)==`${p}:`) return fail(`Port conflict in existing network section: ${id}`);
 }
 if (c.internet_mode=='bridge' && c.ipv6=='1') return fail('Bridge mode delegates IPv6 to downstream; do not request routed DHCPv6');
 let lan_zone=null;
 for (let id,s in model.firewall) if (s['.type']=='zone' && has(list(s.network),'lan')) { if (lan_zone) return fail('Ambiguous LAN firewall zone'); lan_zone=s.name; }
 if (!lan_zone) return fail('Existing LAN firewall zone is required');
 if (c.internet_mode=='pppoe' && (!caps.pppoe || !c.ppp_user || !(c.ppp_password || model.password))) return fail('PPPoE backend, username and password required');
 if (!c.ppp_password) c.ppp_password=model.password || '';
 for (let key in ['ipv6','iptv_unicast','takeover_proxy']) if (c[key] && !has(['0','1'],c[key])) return fail('Invalid boolean option');
 let out={success:true,config:c,network:{},firewall:{},dhcp:{},igmpproxy:{},bridge_id,remaining:filter(before,p=>!has(used,p)),proxy:c.iptv_mode=='proxy'};
 if (!has(out.remaining,c.management_port)) return fail('Management port would be removed');
 /* Previously reserved service ports are returned to LAN unless used again. */
 for (let p in keys(model.owned_ports)) if (!has(used,p) && !has(out.remaining,p)) push(out.remaining,p);
 if (c.internet_mode!='off') {
  let dev=add_vlan(out,'xr_inet_tag',c.uplink,iv,ip);
  if (c.internet_mode=='bridge') add_bridge(out,'xr_inet',dev,c.internet_port);
  else {
   let options={proto:c.internet_mode,device:dev,peerdns:'1',defaultroute:'1'};
   if (c.internet_mode=='pppoe') { options.username=c.ppp_user;options.password=c.ppp_password;options.ipv6=c.ipv6=='1'?'1':'0'; }
   out.network.xr_wan=section('interface',options);
   let nets=['xr_wan'];
   if (c.ipv6=='1') { if (!caps.ipv6) return fail('DHCPv6 backend unavailable'); out.network.xr_wan6=section('interface',{proto:'dhcpv6',device:'@xr_wan',reqaddress:'try',reqprefix:'auto'});push(nets,'xr_wan6'); }
   zone(out,'xr_wan',nets,true);
   rule(out,"xr_wan_dhcp","xr_wan","udp","68");
   if (c.ipv6=='1') {
    out.firewall.xr_wan_dhcp6=section('rule',{name:'xr_wan_dhcp6',src:'xr_wan',proto:'udp',dest_port:'546',src_ip:'fc00::/6',family:'ipv6',target:'ACCEPT'});
    out.firewall.xr_wan_icmp6=section('rule',{name:'xr_wan_icmp6',src:'xr_wan',proto:'icmp',family:'ipv6',icmp_type:['echo-request','echo-reply','destination-unreachable','packet-too-big','time-exceeded','bad-header','unknown-header-type','router-advertisement','neighbour-solicitation','neighbour-advertisement'],limit:'1000/sec',target:'ACCEPT'});
    out.firewall.xr_wan_icmp6_forward=section('rule',{name:'xr_wan_icmp6_forward',src:'xr_wan',dest:lan_zone,proto:'icmp',family:'ipv6',icmp_type:['destination-unreachable','packet-too-big','time-exceeded','bad-header','unknown-header-type'],limit:'1000/sec',target:'ACCEPT'});
   }
   out.firewall.xr_internet_forward=section('forwarding',{src:lan_zone,dest:'xr_wan'});
  }
 }
 if (c.iptv_mode!='off') {
  let dev=add_vlan(out,'xr_iptv_tag',c.uplink,tv,tp);
  if (c.iptv_mode=='bridge') add_bridge(out,'xr_iptv',dev,c.iptv_port);
  else {
   if (!caps.igmpproxy || !caps.proxy_enabled || !caps.mroute) return fail('IGMP proxy must be installed and boot-enabled with kernel IPv4 multicast routing');
   if (model.proxy_nonowned && c.takeover_proxy!='1') return fail('Existing IGMP proxy config: explicit takeover consent required (backed up)');
   if (!match(c.iptv_address,/^192\.168\.[0-9]{1,3}\.1$/) || number(split(c.iptv_address,'.')[2],0,255)==null) return fail('IPTV downstream address must be a separate 192.168.N.1/24');
    let proposed=network_range(c.iptv_address,'255.255.255.0');
    for (let id,s in model.network) {
     if (s.xr_access=='1' || !s.ipaddr) continue;
     let addresses=list(s.ipaddr), masks=list(s.netmask);
     if (length(masks)>1 && length(masks)!=length(addresses)) return fail('Ambiguous existing IPv4 masks; configure manually');
     for (let i=0;i<length(addresses);i++) {
      let existing=network_range(addresses[i],masks[length(masks)>1?i:0]);
      if (existing==null) return fail('Cannot determine existing IPv4 network; configure its prefix before using IPTV proxy');
      if (proposed.start<=existing.end && existing.start<=proposed.end) return fail('IPTV downstream subnet overlaps existing configuration');
     }
    }
   let sources=split(c.iptv_sources || '', / +/);
   if (!length(sources) || sources[0]=='') return fail('Enter operator-provided multicast source IPv4 CIDR(s)');
   for (let source in sources) {
    let parts=split(source,'/'), octets=split(parts[0],'.');
    if (length(parts)!=2 || length(octets)!=4 || number(parts[1],1,32)==null) return fail('Invalid multicast source CIDR; catch-all /0 is not accepted');
    for (let octet in octets) if (number(octet,0,255)==null) return fail('Invalid multicast source IPv4');
   }
   out.network.xr_iptv_up=section('interface',{proto:'dhcp',device:dev,defaultroute:'0',peerdns:'0',vendorid:c.iptv_vendorid,clientid:c.iptv_clientid});
   out.network.xr_iptv_down=section('interface',{proto:'static',device:c.iptv_port,ipaddr:c.iptv_address,netmask:'255.255.255.0'});
   out.dhcp.xr_iptv=section('dhcp',{interface:'xr_iptv_down',start:'100',limit:'50',leasetime:'12h'});
   zone(out,'xr_iptvu',['xr_iptv_up'],c.iptv_unicast=='1');zone(out,'xr_iptvd',['xr_iptv_down'],false);
   rule(out,"xr_iptv_dhcp_up","xr_iptvu","udp","68");
   rule(out,'xr_iptv_dhcp','xr_iptvd','udp','67');rule(out,'xr_iptv_dns','xr_iptvd','tcp udp','53');
   if (c.iptv_unicast=='1') out.firewall.xr_iptv_forward=section('forwarding',{src:'xr_iptvd',dest:'xr_iptvu'});
   out.igmpproxy.xr_proxy=section('igmpproxy',{quickleave:'1'});
   out.igmpproxy.xr_up=section('phyint',{network:'xr_iptv_up',zone:'xr_iptvu',direction:'upstream',altnet:sources});
   out.igmpproxy.xr_down=section('phyint',{network:'xr_iptv_down',zone:'xr_iptvd',direction:'downstream'});
  }
 }
 for (let pkg in ["network","firewall","dhcp","igmpproxy"]) for (let id,s in out[pkg]) {
  let existing=model[pkg]?.[id];
  if (existing && existing.xr_access!="1") return fail("Generated section name conflicts with existing configuration");
  if (pkg=="network" && s.name) for (let oldid,old in model.network) if (oldid!=id && old.name==s.name && old.xr_access!="1") return fail("Generated device name conflicts with existing configuration");
  s.xr_access="1";
 }
 return out;
}
