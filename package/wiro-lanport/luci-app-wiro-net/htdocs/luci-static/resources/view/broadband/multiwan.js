'use strict';
'require view';
'require form';
'require uci';
'require wiro.net as wnet';

/*
 * Network > Broadband > Multi-WAN: how the WAN lines add up. wiro-netplan
 * turns this into mwan3 interfaces, members and one policy; HTTPS stays on
 * one line per destination so logins keep their public address.
 */
return view.extend({
	load: function() {
		return wnet.load();
	},

	render: function(data) {
		var m, s, o, mw = data.mwan3, wans = wnet.wans();


		m = new form.Map('wiro_net', '多宽带叠加',
			'把多条宽带（光纤、网口改成的 WAN、聚合口、单线多拨）合在一起用。<b>负载均衡</b>：新连接按权重分到各条线路，总带宽叠加，单个下载仍走一条线；<b>主备切换</b>：只用优先级最高的线路，它断了自动切到下一条。HTTPS 会固定走同一条线，避免登录掉线。');

		s = m.section(form.NamedSection, 'multiwan', 'multiwan', '叠加方式');
		s.addremove = false;

		o = s.option(form.ListValue, 'mode', '模式');
		o.value('balance', '负载均衡（按权重叠加带宽）');
		o.value('failover', '主备切换（断线自动切换）');
		o.value('off', '关闭');
		o.default = 'balance';
		o.description = (wans.length < 2)
			? '目前只有 %d 条宽带，至少两条时叠加才会生效。可以在「端口与宽带」把网口改成 WAN，或者开启单线多拨。'.format(wans.length)
			: '目前共 %d 条宽带。'.format(wans.length);

		o = s.option(form.DynamicList, 'track_ip', '线路检测地址',
			'定时 ping 这些地址判断每条线路是否可用，任意一个能通即视为在线。');
		o.datatype = 'ip4addr';
		o.placeholder = '223.5.5.5';

		s = m.section(form.TableSection, 'wan', '各条线路');
		s.anonymous = false;
		s.addremove = false;
		s.filter = function(sid) { return wans.indexOf(sid) > -1; };
		s.sectiontitle = function(sid) { return wnet.wanLabel(sid); };

		o = s.option(form.DummyValue, '_state', '状态');
		o.cfgvalue = function(sid) { return wnet.mwanBadge(mw, sid); };

		o = s.option(form.ListValue, 'weight', '权重');
		for (var i = 1; i <= 10; i++)
			o.value('' + i);
		o.default = '1';
		o.description = '负载均衡时生效，带宽大的线路给更大权重。';

		o = s.option(form.ListValue, 'priority', '主备优先级');
		for (var j = 1; j <= 5; j++)
			o.value('' + j, j == 1 ? '1（最优先）' : '' + j);
		o.default = '2';

		return m.render().then(function(node) {
			return E([], [
				wnet.notes(data.plan),
				node,
				E('p', {}, [ '需要按目标地址、端口分流等高级规则时，可用 ',
					E('a', { 'href': L.url('admin/network/mwan3') }, 'MultiWAN 管理器'),
					'（自定义的规则会保留，本页管理的条目带 wiro 标记）。' ])
			]);
		});
	}
});
