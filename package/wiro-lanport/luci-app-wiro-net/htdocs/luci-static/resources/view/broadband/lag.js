'use strict';
'require view';
'require form';
'require fs';
'require uci';
'require wiro.net as wnet';

/*
 * Network > Broadband > Link aggregation: bond two or more copper ports into
 * bond-lag, for a LACP switch or NAS (local network) or an upstream that
 * supports bonding (WAN). wiro-netplan builds the bonding device and places
 * it in br-lan or behind the wanlag interface.
 */
return view.extend({
	load: function() {
		return Promise.all([
			wnet.load(),
			L.resolveDefault(fs.read('/proc/net/bonding/bond-lag'), '')
		]);
	},

	render: function(data) {
		var m, s, o;
		var iptvPort = (uci.get('iptv', 'config', 'enabled') == '1') ? uci.get('iptv', 'config', 'lan_port') : null;

		m = new form.Map('wiro_net', '链路聚合',
			'把两个或更多网口绑成一条逻辑链路（bond-lag），带宽相加并且一根线断了不掉线。<b>对端必须支持链路聚合</b>：802.3ad（LACP）需要对端交换机 / NAS 也开启 LACP；其他模式见下方说明。聚合口不是用来叠加两条宽带的，叠加宽带请用「多宽带叠加」。');

		s = m.section(form.NamedSection, 'lag', 'lag', '聚合设置');
		s.addremove = false;

		o = s.option(form.Flag, 'enabled', '启用');
		o.rmempty = false;

		o = s.option(form.MultiValue, 'ports', '成员网口');
		wnet.PORTS.forEach(function(p) {
			if (p != iptvPort)
				o.value(p, p.toUpperCase());
		});
		o.depends('enabled', '1');
		o.validate = function(sid, value) {
			var ports = L.toArray(this.formvalue(sid));
			if (this.section.formvalue(sid, 'enabled') != '1')
				return true;
			if (ports.length < 2)
				return '至少选择两个网口。';
			var usage = this.section.formvalue(sid, 'usage');
			var lanLeft = wnet.PORTS.filter(function(p) {
				return ports.indexOf(p) < 0 && wnet.portRole(p) == 'lan';
			}).length;
			if (usage == 'wan' && lanLeft < 1)
				return '聚合口用作 WAN 时，至少还要留一个网口在局域网。';
			return true;
		};
		o.description = '选中的网口会离开原来的用途（局域网 / 桥接 / WAN）。';

		o = s.option(form.ListValue, 'mode', '聚合模式');
		o.value('802.3ad', '802.3ad LACP（推荐，对端需开启 LACP）');
		o.value('balance-xor', '静态聚合 balance-xor（对端需配置静态 trunk）');
		o.value('balance-rr', '轮询 balance-rr（对端需配置静态 trunk）');
		o.value('active-backup', '主备 active-backup（对端无需配置，只做冗余）');
		o.default = '802.3ad';
		o.depends('enabled', '1');

		o = s.option(form.ListValue, 'usage', '聚合口用途');
		o.value('lan', '局域网（接交换机 / NAS）');
		o.value('wan', 'WAN 上网（接支持聚合的上游）');
		o.default = 'lan';
		o.depends('enabled', '1');
		o.description = '用作 WAN 时，拨号或地址在「端口与宽带」的「聚合口」行设置（默认 DHCP）。';

		var state = data[1] ? E('pre', { 'style': 'white-space:pre-wrap' }, data[1]) : E('em', {}, '聚合口未运行。');

		return m.render().then(function(node) {
			return E([], [ wnet.notes(data[0].plan), node,
				E('div', { 'class': 'cbi-section' }, [ E('h3', {}, '运行状态'), state ]) ]);
		});
	}
});
