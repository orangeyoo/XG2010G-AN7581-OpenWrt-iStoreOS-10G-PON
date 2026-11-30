// SPDX-License-Identifier: Apache-2.0

'use strict';
'require form';
'require ui';
'require uci';
'require view';

/*
 * Internet access over the PON data path: the wan interface rides on pon0,
 * optionally through an operator VLAN (pon0.<vid>), using DHCP or PPPoE.
 * When a copper port bridges the same VLAN (Network > Interfaces > lanN,
 * "Optical bridge"), wan dials over that bridge instead, or stays off so the
 * downstream router dials alone. Writes network.wan, network.wan6 and the
 * VLAN device for pon0.<vid>.
 *
 * Copyright (C) 2026 Orangeyoo@50848
 */
var PON_DEVICE = 'pon0';
var VLAN_SECTION = 'pon_wan_vlan';

function deviceByName(name) {
	var s = uci.sections('network', 'device').filter(function(d) { return d.name == name; })[0];
	return s ? s['.name'] : null;
}

function lowerName(vid) {
	return vid ? PON_DEVICE + '.' + vid : PON_DEVICE;
}

/* The PON lower device (pon0 or pon0.<vid>) behind wan's device. */
function wanLower(device) {
	var sid = deviceByName(device);

	if (sid && uci.get('network', sid, 'type') == 'bridge')
		return L.toArray(uci.get('network', sid, 'ports')).filter(function(p) {
			return p == PON_DEVICE || p.indexOf(PON_DEVICE + '.') == 0;
		})[0] || PON_DEVICE;

	return device || PON_DEVICE;
}

/* A bridge carrying the lower device for a bridged copper port, if any. */
function bridgeOf(lower) {
	var s = uci.sections('network', 'device').filter(function(d) {
		return d.type == 'bridge' && L.toArray(d.ports).indexOf(lower) > -1;
	})[0];
	return s ? s.name : null;
}

function currentSettings() {
	var lower = wanLower(uci.get('network', 'wan', 'device'));
	var vlan = '', pcp = '0';
	var m = /^pon0\.(\d+)$/.exec(lower);

	if (m) {
		vlan = m[1];
		(L.toArray(uci.get('network', deviceByName(lower), 'egress_qos_mapping'))).forEach(function(map) {
			var q = /^0:([0-7])$/.exec(map);
			if (q)
				pcp = q[1];
		});
	}

	var proto = uci.get('network', 'wan', 'proto') === 'pppoe' ? 'pppoe' : 'dhcp';
	if (uci.get('network', 'wan', 'disabled') == '1')
		proto = 'off';

	return {
		proto: proto,
		vlan: vlan,
		pcp: pcp,
		username: uci.get('network', 'wan', 'username') || '',
		password: uci.get('network', 'wan', 'password') || '',
		ipv6: uci.get('network', 'wan', 'ipv6') === '0' ? '0' : '1'
	};
}

return view.extend({
	load: function() {
		return uci.load('network');
	},

	render: function() {
		var m, s, o;

		this.data = { internet: currentSettings() };
		m = new form.JSONMap(this.data, _('PON Internet access'),
			_('Configure the WAN connection carried over the optical line. Most operators require PPPoE with the account from the broadband contract; some also require a VLAN ID.') + ' ' +
			_('To let a router behind a LAN port dial instead, set that port to "Optical bridge" under Network > Interfaces.'));

		s = m.section(form.NamedSection, 'internet', 'internet');

		o = s.option(form.ListValue, 'proto', _('Connection type'));
		o.value('pppoe', _('PPPoE dial-up'));
		o.value('dhcp', _('DHCP (automatic address)'));
		o.value('off', _('Off (a bridged downstream router dials)'));

		o = s.option(form.Value, 'username', _('PPPoE username'));
		o.depends('proto', 'pppoe');
		o.rmempty = false;
		o.validate = function(sectionId, value) {
			if (this.section.formvalue(sectionId, 'proto') === 'pppoe' && !value)
				return _('The PPPoE username is required.');
			return true;
		};

		o = s.option(form.Value, 'password', _('PPPoE password'));
		o.password = true;
		o.depends('proto', 'pppoe');
		o.rmempty = false;
		o.validate = function(sectionId, value) {
			if (this.section.formvalue(sectionId, 'proto') === 'pppoe' && !value)
				return _('The PPPoE password is required.');
			return true;
		};

		o = s.option(form.Value, 'vlan', _('Internet VLAN ID'),
			_('Leave empty when the operator delivers Internet untagged. Otherwise enter the VLAN ID assigned by the operator (1-4094).'));
		o.datatype = 'range(1,4094)';
		o.placeholder = _('untagged');
		o.depends('proto', 'pppoe');
		o.depends('proto', 'dhcp');

		o = s.option(form.ListValue, 'pcp', _('802.1p priority'));
		for (var i = 0; i < 8; i++)
			o.value(String(i), String(i));
		o.depends({ proto: /^(pppoe|dhcp)$/, vlan: /^[0-9]+$/ });

		o = s.option(form.Flag, 'ipv6', _('Obtain IPv6'));
		o.default = '1';
		o.depends('proto', 'pppoe');
		o.depends('proto', 'dhcp');

		this.map = m;
		return m.render();
	},

	writeNetwork: function(cfg) {
		if (!uci.get('network', 'wan'))
			uci.add('network', 'interface', 'wan');

		if (cfg.proto == 'off') {
			uci.set('network', 'wan', 'disabled', '1');
			if (uci.get('network', 'wan6'))
				uci.set('network', 'wan6', 'disabled', '1');
			return;
		}

		var vid = cfg.vlan ? String(+cfg.vlan) : '';
		var lower = lowerName(vid);
		var pppoe = cfg.proto === 'pppoe';

		if (vid) {
			var vsid = deviceByName(lower);
			if (!vsid) {
				vsid = uci.get('network', VLAN_SECTION) ? VLAN_SECTION : uci.add('network', 'device', VLAN_SECTION);
				uci.set('network', vsid, 'type', '8021q');
				uci.set('network', vsid, 'ifname', PON_DEVICE);
			}
			uci.set('network', vsid, 'vid', vid);
			uci.set('network', vsid, 'name', lower);
			uci.set('network', vsid, 'egress_qos_mapping', [ '0:' + (cfg.pcp || '0') ]);
		}

		/* Drop our old VLAN device once neither wan nor a bridge uses it. */
		var old = uci.get('network', VLAN_SECTION, 'name');
		if (old && old != lower && !bridgeOf(old))
			uci.remove('network', VLAN_SECTION);

		/* A bridged VLAN is reached through its bridge, shared with the port. */
		var device = bridgeOf(lower) || lower;

		uci.set('network', 'wan', 'device', device);
		uci.set('network', 'wan', 'proto', cfg.proto);
		uci.unset('network', 'wan', 'disabled');
		if (pppoe) {
			uci.set('network', 'wan', 'username', cfg.username);
			uci.set('network', 'wan', 'password', cfg.password);
			uci.set('network', 'wan', 'ipv6', cfg.ipv6 === '0' ? '0' : 'auto');
		} else {
			uci.unset('network', 'wan', 'username');
			uci.unset('network', 'wan', 'password');
			uci.unset('network', 'wan', 'ipv6');
		}

		/* PPPoE negotiates IPv6 itself; DHCPv6 follows the WAN device otherwise. */
		if (pppoe || cfg.ipv6 === '0') {
			if (uci.get('network', 'wan6'))
				uci.set('network', 'wan6', 'disabled', '1');
		} else {
			if (!uci.get('network', 'wan6'))
				uci.add('network', 'interface', 'wan6');
			uci.set('network', 'wan6', 'proto', 'dhcpv6');
			uci.set('network', 'wan6', 'device', device);
			uci.unset('network', 'wan6', 'disabled');
		}
	},

	handleSave: function() {
		var self = this;

		return this.map.save().then(function() {
			self.writeNetwork(self.data.internet);
			return uci.save();
		});
	},

	handleSaveApply: function(ev, mode) {
		return this.handleSave(ev).then(function() {
			ui.changes.apply(mode == '0');
		});
	},

	handleReset: null
});
