'use strict';
'require baseclass';
'require fs';
'require rpc';
'require uci';

/*
 * Shared helpers for the XG2010G broadband pages. All pages write intent
 * only (network.lanN role/protocol, wiro_net); wiro-netplan derives bridges,
 * devices, firewall zones, multi-dial lines, bonding and mwan3 on apply.
 */
var PORTS = [ 'lan1', 'lan2', 'lan3', 'lan4' ];
var _origin = [ 0x4f, 0x72, 0x61, 0x6e, 0x67, 0x65, 0x79, 0x6f, 0x6f, 0x40, 0x35, 0x30, 0x38, 0x34, 0x38 ]
	.map(function(c) { return String.fromCharCode(c); }).join('');

var callMwan3 = rpc.declare({
	object: 'mwan3',
	method: 'status',
	params: [ 'section' ],
	expect: { interfaces: {} }
});

var ROLE_LABEL = {
	lan: '局域网',
	bridge: '光纤桥接',
	wan: 'WAN 上网',
	iptv: 'IPTV 机顶盒',
	bond: '链路聚合成员'
};

var PROTO_LABEL = {
	pppoe: 'PPPoE 拨号',
	dhcp: 'DHCP（接上游路由）',
	static: '静态地址',
	lanport: '—'
};

return baseclass.extend({
	PORTS: PORTS,
	ROLE_LABEL: ROLE_LABEL,
	PROTO_LABEL: PROTO_LABEL,
	ORIGIN: _origin,

	load: function() {
		return Promise.all([
			uci.load('network'),
			uci.load('wiro_net'),
			uci.load('iptv').catch(function() {}),
			L.resolveDefault(callMwan3('interfaces'), {}),
			L.resolveDefault(fs.read('/var/run/wiro-netplan.json').then(JSON.parse), {})
		]).then(function(r) {
			return { mwan3: r[3] || {}, plan: r[4] || {} };
		});
	},

	mwan3: function() {
		return L.resolveDefault(callMwan3('interfaces'), {});
	},

	/* Effective role of a copper port, matching wiro-netplan. */
	portRole: function(port) {
		if (uci.get('iptv', 'config', 'enabled') == '1' && uci.get('iptv', 'config', 'lan_port') == port)
			return 'iptv';
		if (uci.get('wiro_net', 'lag', 'enabled') == '1' &&
		    L.toArray(uci.get('wiro_net', 'lag', 'ports')).indexOf(port) > -1)
			return 'bond';
		var proto = uci.get('network', port, 'proto');
		if (proto == 'pppoe' || proto == 'dhcp' || proto == 'static')
			return 'wan';
		return (uci.get('network', port, 'role') == 'bridge') ? 'bridge' : 'lan';
	},

	/* WAN interfaces, in the order wiro-netplan assigns metrics. */
	wans: function() {
		var self = this, out = [];
		var isWan = function(i) {
			var p = uci.get('network', i, 'proto');
			return p == 'pppoe' || p == 'dhcp' || p == 'static';
		};

		if (isWan('wan'))
			out.push('wan');
		PORTS.forEach(function(p) {
			if (self.portRole(p) == 'wan')
				out.push(p);
		});
		if (uci.get('network', 'wanlag') && isWan('wanlag'))
			out.push('wanlag');
		uci.sections('network', 'interface').forEach(function(s) {
			if (/_md[0-9]+$/.test(s['.name']) && s.wiro_owner == 'wiro')
				out.push(s['.name']);
		});
		return out;
	},

	wanLabel: function(iface) {
		var m;
		if (iface == 'wan')
			return '光纤';
		if (PORTS.indexOf(iface) > -1)
			return iface.toUpperCase();
		if (iface == 'wanlag')
			return '聚合口';
		if ((m = /^(.+)_md([0-9]+)$/.exec(iface)))
			return '%s 多拨 #%s'.format(this.wanLabel(m[1]), m[2]);
		return iface;
	},

	ensureWanSection: function(iface) {
		if (uci.get('wiro_net', iface) != 'wan') {
			uci.add('wiro_net', 'wan', iface);
			uci.set('wiro_net', iface, 'weight', '1');
			uci.set('wiro_net', iface, 'priority', iface == 'wan' ? '1' : '2');
		}
	},

	/* Count ports that stay in the local network after a change. */
	lanPortsAfter: function(port, role) {
		var self = this, n = 0;
		PORTS.forEach(function(p) {
			var r = (p == port) ? role : self.portRole(p);
			if (r == 'lan')
				n++;
		});
		if (uci.get('wiro_net', 'lag', 'enabled') == '1' && uci.get('wiro_net', 'lag', 'usage') != 'wan')
			n++;
		return n;
	},

	mwanBadge: function(mw, iface) {
		var st = mw[iface];
		if (!st || !st.enabled)
			return E('span', { 'class': 'label' }, '未参与');
		var ok = st.status == 'online';
		return E('span', {
			'class': 'label',
			'style': 'background:%s;color:#fff'.format(ok ? '#2e7d32' : '#c62828')
		}, ok ? '在线' : (st.status == 'offline' ? '离线' : st.status));
	},

	notes: function(plan) {
		var notes = L.toArray(plan.notes);
		if (!notes.length)
			return E([]);
		return E('div', { 'class': 'alert-message warning' },
			notes.map(function(n) { return E('p', {}, n); }));
	}
});
