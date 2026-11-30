#!/bin/sh
# Per-port role for the XG2010G copper ports. The interface carries no L3
# configuration; LuCI places the port either in br-lan or in a bridge with the
# optical VLAN (pon0.<vid>), and points the interface device at that port or
# bridge so netifd brings it up.

[ -n "$INCLUDE_ONLY" ] || {
	. /lib/functions.sh
	. ../netifd-proto.sh
	init_proto "$@"
}

proto_lanport_init_config() {
	available=1
	proto_config_add_string port
	proto_config_add_string role
	proto_config_add_string vlan
	proto_config_add_string pcp
}

proto_lanport_setup() {
	local config="$1" iface="$2"

	proto_init_update "$iface" 1
	proto_send_update "$config"
}

proto_lanport_teardown() {
	return 0
}

[ -n "$INCLUDE_ONLY" ] || {
	add_protocol lanport
}
