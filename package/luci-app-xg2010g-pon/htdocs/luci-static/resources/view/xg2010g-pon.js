'use strict';
'require view';
'require rpc';
'require poll';

var callStatus = rpc.declare({
	object: 'luci.xg2010g_pon',
	method: 'getStatus',
	params: []
});

var rows = [
	[ 'mode',      _('PON mode (uci pon)') ],
	[ 'net_pon',   _('pon (PON WAN) operstate') ],
	[ 'net_pon0',  _('pon0 operstate') ],
	[ 'net_omci',  _('omci operstate') ],
	[ 'net_oam',   _('oam operstate') ],
	[ 'lan_lan1',  _('lan1 (10G) state/speed') ],
	[ 'lan_lan2',  _('lan2 (10G) state/speed') ],
	[ 'lan_lan3',  _('lan3 (2.5G) state/speed') ],
	[ 'modules',   _('Loaded driver modules') ],
	[ 'firmware',  _('PON firmware blob (A60993)') ],
	[ 'ponctl',    _('ponctl helper') ]
];

return view.extend({
	title: _('PON Status'),

	render: function() {
		var statusTable = E('table', { 'class': 'table' }, [
			E('tr', { 'class': 'tr table-titles' }, [
				E('th', { 'class': 'th' }, _('Item')),
				E('th', { 'class': 'th' }, _('Value'))
			])
		]);
		var logBox = E('pre', { 'class': 'ucli', 'style': 'white-space:pre-wrap' }, '');
		var errBox = E('div', { 'class': 'alert-message warning', 'style': 'display:none' }, '');

		poll.add(L.bind(function() {
			return callStatus().then(L.bind(function(data) {
				var body = [];
				for (var i = 0; i < rows.length; i++) {
					var k = rows[i][0];
					body.push(E('tr', { 'class': 'tr' }, [
						E('td', { 'class': 'td' }, rows[i][1]),
						E('td', { 'class': 'td' }, (data[k] !== undefined && data[k] !== '') ? String(data[k]) : '-')
					]));
				}
				var titles = statusTable.querySelector('.table-titles');
				statusTable.clear();
				statusTable.appendChild(titles);
				for (var j = 0; j < body.length; j++)
					statusTable.appendChild(body[j]);

				logBox.textContent = data.log || _('(no pon-related log lines)');
				errBox.style.display = 'none';
			}, this), L.bind(function() {
				errBox.textContent = _('Failed to query the status plugin (luci.xg2010g_pon).');
				errBox.style.display = '';
			}, this));
		}, this), 5);

		return E([
			E('h2', {}, _('PON Status')),
			E('div', { 'class': 'cbi-map-descr' },
				_('Read-only status of the PON WAN, Ethernet ports, xPON driver modules and PON firmware.')),
			errBox,
			statusTable,
			E('h2', {}, _('Recent log (pon/xpon/pcm)')),
			logBox
		]);
	},

	handleSaveApply: null,
	handleSave: null,
	handleReset: null
});
