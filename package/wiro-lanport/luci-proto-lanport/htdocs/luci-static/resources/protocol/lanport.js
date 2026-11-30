'use strict';
'require uci';
'require form';
'require network';

/*
 * XG2010G per-port role. lan1..lan4 each have an interface. With this
 * protocol the port carries no address and its role decides where it goes:
 * the local network (br-lan) or a bridge to an operator VLAN on the fibre.
 * Switching the protocol to PPPoE, DHCP client or static turns the port into
 * a WAN line instead. IPTV and link aggregation claim ports from their own
 * pages. wiro-netplan derives bridges, devices, firewall zones and multi-WAN
 * from these settings when the change is applied.
 *
 * Copyright (C) 2026 Orangeyoo@50848
 */
var PORTS = [ 'lan1', 'lan2', 'lan3', 'lan4' ];

return network.registerProtocol('lanport', {
	getI18n: function() {
		return _('Ethernet port');
	},

	getPackageName: function() {
		return 'luci-proto-lanport';
	},

	isCreateable: function(ifname) {
		return Promise.resolve(null);
	},

	renderFormOptions: function(s) {
		var o, sid = this.sid;
		var role = uci.get('network', sid, 'role');
		var managed = (role == 'iptv' || role == 'bond');

		/* The plan owns the device; it follows the port role. */
		o = s.getOption('_net_device');
		if (o)
			o.readonly = true;

		o = s.taboption('general', form.ListValue, 'port', _('Physical port'));
		PORTS.forEach(function(p) { o.value(p, p.toUpperCase()); });
		o.rmempty = false;
		o.readonly = true;

		if (managed) {
			o = s.taboption('general', form.DummyValue, '_managed', _('Port role'));
			o.rawhtml = true;
			o.cfgvalue = function() {
				return (role == 'iptv')
					? _('IPTV set-top box port, managed on the <a href="%s">IPTV</a> page.').format(L.url('admin/network/iptv'))
					: _('Link aggregation member, managed on the <a href="%s">Link aggregation</a> page.').format(L.url('admin/network/broadband/lag'));
			};
			return;
		}

		o = s.taboption('general', form.ListValue, 'role', _('Port role'),
			_('<em>Local network</em> keeps the port in the router LAN (br-lan). <em>Optical bridge</em> connects the port directly to an operator VLAN on the fibre, so a router behind this port dials PPPoE itself, like the binding on an operator ONT.') + '<br />' +
			_('To use the port as a WAN line (PPPoE dial-up or an upstream router), switch the protocol above to PPPoE, DHCP client or static address.'));
		o.value('lan', _('Local network (router)'));
		o.value('bridge', _('Optical bridge (downstream router dials)'));
		o.default = 'lan';
		o.rmempty = false;

		o = s.taboption('general', form.Value, 'vlan', _('Operator VLAN ID'),
			_('VLAN carrying the bridged service, for example 10 for China Unicom Internet. Leave empty when the operator delivers it untagged.'));
		o.datatype = 'range(1,4094)';
		o.placeholder = _('untagged');
		o.depends('role', 'bridge');

		o = s.taboption('general', form.ListValue, 'pcp', _('802.1p priority'));
		for (var i = 0; i < 8; i++)
			o.value(String(i), String(i));
		o.default = '0';
		o.depends('role', 'bridge');
	}
});
