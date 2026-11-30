'use strict';
'require view';
'require form';
'require uci';
'require network';
'require wiro.net as wnet';

/*
 * Network > Broadband > Multi-dial: extra PPPoE sessions on one line over
 * macvlan devices, each with its own MAC. wiro-netplan creates the devices
 * and interfaces, copies the account and adds them to multi-WAN.
 */
return view.extend({
	load: function() {
		return Promise.all([ wnet.load(), network.getNetworks() ]);
	},

	render: function(data) {
		var m, s, o, mw = data[0].mwan3, nets = data[1];
		var pppoe = wnet.wans().filter(function(w) {
			return uci.get('network', w, 'proto') == 'pppoe' && !/_md[0-9]+$/.test(w);
		});

		m = new form.Map('wiro_net', '单线多拨',
			'在同一条宽带上用同一个账号同时建立多个 PPPoE 拨号，再通过多宽带叠加把带宽合起来。<b>需要运营商允许同一账号多拨</b>，很多地区只允许 1 个在线，多出来的拨号会认证失败或互相顶掉；开启后请看下方各线路是否都拿到地址。');

		s = m.section(form.NamedSection, 'multidial', 'multidial', '多拨设置');
		s.addremove = false;

		o = s.option(form.Flag, 'enabled', '启用');
		o.rmempty = false;

		o = s.option(form.ListValue, 'base', '基于哪条宽带');
		pppoe.forEach(function(w) { o.value(w, '%s（%s）'.format(wnet.wanLabel(w), uci.get('network', w, 'username') || '')); });
		if (!pppoe.length)
			o.value('', '没有 PPPoE 宽带，请先在「端口与宽带」或「PON → 上网设置」配置拨号');
		o.depends('enabled', '1');

		o = s.option(form.ListValue, 'count', '拨号总数');
		for (var i = 2; i <= 8; i++)
			o.value('' + i, '%d 拨'.format(i));
		o.default = '2';
		o.description = '包含原来那一拨。';
		o.depends('enabled', '1');

		var lines = wnet.wans().filter(function(w) { return /_md[0-9]+$/.test(w); });
		var status = E('table', { 'class': 'table' }, [
			E('tr', { 'class': 'tr table-titles' }, [ '线路', '地址', '叠加状态' ].map(function(h) { return E('th', { 'class': 'th' }, h); }))
		].concat(lines.map(function(w) {
			var net = nets.filter(function(n) { return n.getName() == w; })[0];
			return E('tr', { 'class': 'tr' }, [
				E('td', { 'class': 'td' }, wnet.wanLabel(w)),
				E('td', { 'class': 'td' }, net && net.isUp() ? (net.getIPAddr() || '已连接') : '未拨通'),
				E('td', { 'class': 'td' }, wnet.mwanBadge(mw, w))
			]);
		})));

		return m.render().then(function(node) {
			return E([], [ wnet.notes(data[0].plan), node,
				lines.length ? E('div', { 'class': 'cbi-section' }, [ E('h3', {}, '多拨线路'), status ]) : E([]) ]);
		});
	}
});
