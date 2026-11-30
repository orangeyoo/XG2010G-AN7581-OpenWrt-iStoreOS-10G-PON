#!/bin/sh

. /lib/functions.sh
. /lib/functions/system.sh

mode="$1"
steering_flows="$(uci -q get 'network.@globals[0].steering_flows')"
opts=""

case "$steering_flows" in
	''|*[!0-9]*) ;;
	*) [ "$steering_flows" -gt 0 ] && opts="-l $steering_flows" ;;
esac

/usr/libexec/network/packet-steering.uc $opts "$mode"

[ "$mode" != "0" ] || exit 0
