'use strict';
'require view';
'require dom';
'require poll';
'require ui';
'require uci';
'require network';
'require wiro.net as wnet';

/*
 * Network > Broadband > Overview: one table for the fibre line, the four
 * copper ports and the aggregated port. Each row shows the role, the
 * connection, live state and its share in multi-WAN; the edit dialog changes
 * the role of a copper port. Applying runs wiro-netplan through the config
 * trigger, which updates bridges, firewall zones and mwan3.
 */

var KIND = [
	[ 'lan', '局域网（本机路由）' ],
	[ 'bridge', '光纤桥接（下游路由器拨号）' ],
	[ 'pppoe', 'WAN：PPPoE 拨号' ],
	[ 'dhcp', 'WAN：DHCP（接上游路由器）' ],
	[ 'static', 'WAN：静态地址' ]
];

function kindOf(iface) {
	var proto = uci.get('network', iface, 'proto');
	if (proto == 'pppoe' || proto == 'dhcp' || proto == 'static')
		return proto;
	return (uci.get('network', iface, 'role') == 'bridge') ? 'bridge' : 'lan';
}

function field(label, node, hint) {
	return E('div', { 'class': 'cbi-value' }, [
		E('label', { 'class': 'cbi-value-title' }, label),
		E('div', { 'class': 'cbi-value-field' }, [ node,
			hint ? E('div', { 'class': 'cbi-value-description' }, hint) : '' ])
	]);
}

function input(value, attrs) {
	return E('input', Object.assign({ 'class': 'cbi-input-text', 'value': value || '' }, attrs || {}));
}

function select(options, value) {
	return E('select', { 'class': 'cbi-input-select' }, options.map(function(o) {
		return E('option', { 'value': o[0], 'selected': (o[0] == value) ? '' : null }, o[1]);
	}));
}

var CLEAR = [ 'username', 'password', 'ipaddr', 'netmask', 'gateway', 'dns', 'ipv6', 'metric', 'vlan', 'pcp', 'role' ];

return view.extend({
	load: function() {
		return Promise.all([ wnet.load(), network.getNetworks() ]);
	},

	statusText: function(nets, iface) {
		var net = nets.filter(function(n) { return n.getName() == iface; })[0];
		if (!net)
			return '—';
		if (uci.get('network', iface, 'disabled') == '1')
			return '已停用';
		var dev = net.getDevice(), parts = [];
		parts.push(net.isUp() ? '已连接' : (dev && dev.getCarrier && !dev.getCarrier() ? '网线未接' : '未连接'));
		if (net.getIPAddr())
			parts.push(net.getIPAddr());
		if (net.isUp() && net.getUptime())
			parts.push('%t'.format(net.getUptime()));
		return parts.join(' · ');
	},

	connText: function(iface) {
		var proto = uci.get('network', iface, 'proto');
		var vlan = uci.get('network', iface, 'vlan');
		var t = wnet.PROTO_LABEL[proto] || proto || '—';
		if (proto == 'pppoe' && uci.get('network', iface, 'username'))
			t += '（%s）'.format(uci.get('network', iface, 'username'));
		if (proto == 'static' && uci.get('network', iface, 'ipaddr'))
			t += '（%s）'.format(uci.get('network', iface, 'ipaddr'));
		if (vlan && proto != 'lanport')
			t += ' · VLAN %s'.format(vlan);
		return t;
	},

	shareText: function(mw, iface, wans) {
		if (wans.indexOf(iface) < 0 || uci.get('network', iface, 'disabled') == '1')
			return '—';
		var mode = uci.get('wiro_net', 'multiwan', 'mode') || 'balance';
		var w = uci.get('wiro_net', iface, 'weight') || '1';
		var p = uci.get('wiro_net', iface, 'priority') || '1';
		return E([], [
			(mode == 'failover') ? '优先级 %s '.format(p) : '权重 %s '.format(w),
			wnet.mwanBadge(mw, iface)
		]);
	},

	render: function(data) {
		var self = this, plan = data[0].plan;
		var box = E('div', { 'class': 'cbi-section' }, this.buildTable(data[0].mwan3, data[1]));

		poll.add(function() {
			return Promise.all([ wnet.mwan3(), network.flushCache().then(function() { return network.getNetworks(); }) ])
				.then(function(r) { dom.content(box, self.buildTable(r[0], r[1])); });
		}, 10);

		var wans = wnet.wans();
		var mode = uci.get('wiro_net', 'multiwan', 'mode') || 'balance';
		var online = wans.filter(function(w) { return uci.get('network', w, 'disabled') != '1'; }).length;
		var summary = E('p', {}, [
			'当前 %d 条宽带；叠加模式：'.format(online),
			E('strong', {}, { balance: '负载均衡（按权重叠加）', failover: '主备切换', off: '关闭' }[mode] || mode),
			online < 2 ? '（只有一条宽带时不启用叠加）' : '',
			'。 ',
			E('a', { 'href': L.url('admin/network/broadband/multiwan') }, '多宽带叠加'), ' · ',
			E('a', { 'href': L.url('admin/network/broadband/multidial') }, '单线多拨'), ' · ',
			E('a', { 'href': L.url('admin/network/broadband/lag') }, '链路聚合'), ' · ',
			E('a', { 'href': L.url('admin/network/iptv') }, 'IPTV')
		]);

		return E('div', { 'class': 'cbi-map' }, [
			E('h2', {}, '端口与宽带'),
			E('div', { 'class': 'cbi-map-descr' },
				'XG2010G 有光纤口和 4 个网口。每个网口可以留在局域网、做光纤桥接给下游路由器拨号，或者改成 WAN 口接另一条宽带 / 上游路由器。多条宽带可以叠加带宽并自动主备切换。'),
			wnet.notes(plan),
			summary,
			box
		]);
	},

	buildTable: function(mw, nets) {
		var self = this;
		var wans = wnet.wans();
		var rows = [];

		rows.push([
			E('strong', {}, '光纤（PON）'),
			(uci.get('network', 'wan', 'disabled') == '1') ? '不拨号（桥接口下游拨号）' : 'WAN 上网',
			(uci.get('network', 'wan', 'disabled') == '1') ? '—' : this.connText('wan'),
			this.statusText(nets, 'wan'),
			this.shareText(mw, 'wan', wans),
			E('a', { 'class': 'btn cbi-button cbi-button-edit', 'href': L.url('admin/network/pon/internet') }, '编辑')
		]);

		wnet.PORTS.forEach(function(port) {
			var role = wnet.portRole(port);
			var roleText = wnet.ROLE_LABEL[role];
			var conn = '—';

			if (role == 'bridge')
				conn = uci.get('network', port, 'vlan') ? '运营商 VLAN %s'.format(uci.get('network', port, 'vlan')) : '不带 VLAN';
			else if (role == 'wan')
				conn = self.connText(port);
			else if (role == 'iptv')
				conn = 'IPTV 业务 VLAN %s'.format(uci.get('iptv', 'config', 'service_vlan') || '?');
			else if (role == 'bond')
				conn = '并入聚合口';

			var edit;
			if (role == 'iptv')
				edit = E('a', { 'class': 'btn cbi-button', 'href': L.url('admin/network/iptv') }, 'IPTV 设置');
			else if (role == 'bond')
				edit = E('a', { 'class': 'btn cbi-button', 'href': L.url('admin/network/broadband/lag') }, '聚合设置');
			else
				edit = E('button', { 'class': 'btn cbi-button cbi-button-edit',
					'click': ui.createHandlerFn(self, 'editPort', port) }, '编辑');

			rows.push([ E('strong', {}, port.toUpperCase()), roleText, conn,
				(role == 'wan') ? self.statusText(nets, port) : self.statusText(nets, port).replace(/ · .*/, ''),
				self.shareText(mw, port, wans), edit ]);
		});

		if (uci.get('wiro_net', 'lag', 'enabled') == '1') {
			var lagWan = uci.get('wiro_net', 'lag', 'usage') == 'wan' && uci.get('network', 'wanlag');
			rows.push([
				E('strong', {}, '聚合口'),
				lagWan ? 'WAN 上网' : '局域网',
				'%s · %s'.format(L.toArray(uci.get('wiro_net', 'lag', 'ports')).join('+').toUpperCase(),
					uci.get('wiro_net', 'lag', 'mode') || '802.3ad') + (lagWan ? ' · ' + this.connText('wanlag') : ''),
				lagWan ? this.statusText(nets, 'wanlag') : '—',
				lagWan ? this.shareText(mw, 'wanlag', wans) : '—',
				lagWan ? E('button', { 'class': 'btn cbi-button cbi-button-edit',
					'click': ui.createHandlerFn(self, 'editPort', 'wanlag') }, '编辑')
					: E('a', { 'class': 'btn cbi-button', 'href': L.url('admin/network/broadband/lag') }, '聚合设置')
			]);
		}

		wans.filter(function(w) { return /_md[0-9]+$/.test(w); }).forEach(function(w) {
			rows.push([ E('span', {}, '↳ ' + wnet.wanLabel(w)), '单线多拨', self.connText(w),
				self.statusText(nets, w), self.shareText(mw, w, wans),
				E('a', { 'class': 'btn cbi-button', 'href': L.url('admin/network/broadband/multidial') }, '多拨设置') ]);
		});

		var table = E('table', { 'class': 'table' }, [
			E('tr', { 'class': 'tr table-titles' }, [ '端口', '用途', '连接', '状态', '宽带叠加', '' ].map(function(h) {
				return E('th', { 'class': 'th' }, h);
			}))
		].concat(rows.map(function(r) {
			return E('tr', { 'class': 'tr' }, r.map(function(c) { return E('td', { 'class': 'td' }, c); }));
		})));

		return table;
	},

	editPort: function(iface) {
		var self = this;
		var isLag = (iface == 'wanlag');
		var kind = kindOf(iface);
		var kinds = isLag ? KIND.slice(2) : KIND;
		if (isLag && kind == 'lan')
			kind = 'dhcp';

		var nodes = {
			kind: select(kinds, kind),
			vlan: input(uci.get('network', iface, 'vlan'), { 'placeholder': '不带 VLAN', 'type': 'number', 'min': 1, 'max': 4094 }),
			pcp: select([0, 1, 2, 3, 4, 5, 6, 7].map(function(i) { return [ '' + i, '' + i ]; }), uci.get('network', iface, 'pcp') || '0'),
			username: input(uci.get('network', iface, 'username'), { 'autocomplete': 'off' }),
			password: input(uci.get('network', iface, 'password'), { 'type': 'password', 'autocomplete': 'new-password' }),
			ipaddr: input(uci.get('network', iface, 'ipaddr'), { 'placeholder': '192.168.10.2' }),
			netmask: input(uci.get('network', iface, 'netmask') || '255.255.255.0'),
			gateway: input(uci.get('network', iface, 'gateway'), { 'placeholder': '192.168.10.1' }),
			dns: input(L.toArray(uci.get('network', iface, 'dns')).join(' '), { 'placeholder': '223.5.5.5 119.29.29.29' }),
			weight: select([1, 2, 3, 4, 5, 6, 7, 8, 9, 10].map(function(i) { return [ '' + i, '' + i ]; }), uci.get('wiro_net', iface, 'weight') || '1'),
			priority: select([1, 2, 3, 4, 5].map(function(i) { return [ '' + i, i == 1 ? '1（最优先）' : '' + i ]; }), uci.get('wiro_net', iface, 'priority') || '2')
		};

		var groups = {
			vlan: field(isLag ? 'VLAN ID' : 'VLAN ID', nodes.vlan, '桥接时填运营商 VLAN（如联通宽带常见 10）；WAN 接上游时一般留空。'),
			pcp: field('802.1p 优先级', nodes.pcp),
			username: field('宽带账号', nodes.username),
			password: field('宽带密码', nodes.password),
			ipaddr: field('IP 地址', nodes.ipaddr),
			netmask: field('子网掩码', nodes.netmask),
			gateway: field('网关', nodes.gateway),
			dns: field('DNS 服务器', nodes.dns, '多个地址用空格分隔'),
			weight: field('叠加权重', nodes.weight, '负载均衡时按权重分配新连接，带宽大的线路给更大权重。'),
			priority: field('主备优先级', nodes.priority, '主备模式下数字小的优先使用。')
		};

		var show = {
			lan: [],
			bridge: [ 'vlan', 'pcp' ],
			pppoe: [ 'username', 'password', 'vlan', 'weight', 'priority' ],
			dhcp: [ 'vlan', 'weight', 'priority' ],
			'static': [ 'ipaddr', 'netmask', 'gateway', 'dns', 'vlan', 'weight', 'priority' ]
		};

		var refresh = function() {
			var k = nodes.kind.value;
			Object.keys(groups).forEach(function(g) {
				groups[g].style.display = (show[k].indexOf(g) > -1) ? '' : 'none';
			});
		};
		nodes.kind.addEventListener('change', refresh);

		var err = E('div', { 'class': 'alert-message error', 'style': 'display:none' });

		ui.showModal('编辑 %s'.format(isLag ? '聚合口' : iface.toUpperCase()), [
			field('用途', nodes.kind),
			groups.username, groups.password, groups.ipaddr, groups.netmask, groups.gateway, groups.dns,
			groups.vlan, groups.pcp, groups.weight, groups.priority,
			err,
			E('div', { 'class': 'right' }, [
				E('button', { 'class': 'btn', 'click': ui.hideModal }, '取消'), ' ',
				E('button', { 'class': 'btn cbi-button-positive important', 'click': ui.createHandlerFn(this, function() {
					var v = {};
					Object.keys(nodes).forEach(function(k) { v[k] = (nodes[k].value || '').trim(); });
					var problem = self.validate(iface, v);
					if (problem) {
						err.textContent = problem;
						err.style.display = '';
						return;
					}
					self.write(iface, v);
					return uci.save().then(function() {
						ui.hideModal();
						return ui.changes.apply(true);
					});
				}) }, '保存并应用')
			])
		]);
		refresh();
	},

	validate: function(iface, v) {
		if (v.vlan && !(+v.vlan >= 1 && +v.vlan <= 4094))
			return 'VLAN ID 需要在 1–4094 之间。';
		if (v.kind == 'pppoe' && (!v.username || !v.password))
			return '请填写宽带账号和密码。';
		if (v.kind == 'static' && (!/^\d+\.\d+\.\d+\.\d+$/.test(v.ipaddr) || !/^\d+\.\d+\.\d+\.\d+$/.test(v.netmask)))
			return '请填写有效的 IP 地址和子网掩码。';
		if (wnet.PORTS.indexOf(iface) > -1) {
			var r = (v.kind == 'lan') ? 'lan' : (v.kind == 'bridge' ? 'bridge' : 'wan');
			if (wnet.lanPortsAfter(iface, r) < 1)
				return '至少保留一个网口在局域网里，否则无法再进入管理页面。';
		}
		return null;
	},

	write: function(iface, v) {
		CLEAR.forEach(function(o) {
			if (o != 'metric')
				uci.unset('network', iface, o);
		});

		if (v.kind == 'lan' || v.kind == 'bridge') {
			uci.set('network', iface, 'proto', 'lanport');
			uci.set('network', iface, 'role', v.kind);
			uci.unset('network', iface, 'metric');
			if (v.kind == 'bridge') {
				if (v.vlan)
					uci.set('network', iface, 'vlan', '' + (+v.vlan));
				uci.set('network', iface, 'pcp', v.pcp || '0');
			}
			return;
		}

		uci.set('network', iface, 'proto', v.kind);
		uci.set('network', iface, 'role', 'wan');
		if (v.vlan)
			uci.set('network', iface, 'vlan', '' + (+v.vlan));
		if (v.kind == 'pppoe') {
			uci.set('network', iface, 'username', v.username);
			uci.set('network', iface, 'password', v.password);
			uci.set('network', iface, 'ipv6', 'auto');
		}
		else if (v.kind == 'static') {
			uci.set('network', iface, 'ipaddr', v.ipaddr);
			uci.set('network', iface, 'netmask', v.netmask);
			if (v.gateway)
				uci.set('network', iface, 'gateway', v.gateway);
			if (v.dns)
				uci.set('network', iface, 'dns', v.dns.split(/\s+/));
		}

		wnet.ensureWanSection(iface);
		uci.set('wiro_net', iface, 'weight', v.weight || '1');
		uci.set('wiro_net', iface, 'priority', v.priority || '2');
	},

	handleSave: null,
	handleSaveApply: null,
	handleReset: null
});
