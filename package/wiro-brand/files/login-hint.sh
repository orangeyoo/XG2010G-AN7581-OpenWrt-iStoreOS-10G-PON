#!/bin/sh
set -eu

root=${1:?missing package root}
themes="$root/usr/share/ucode/luci/template/themes"
hint='<p class="wiro-community" style="text-align:center;margin:1rem 0;line-height:1.6">本固件更新QQ群：<strong>1061612207</strong></p>'

for theme in argon bootstrap bootstrap-dark bootstrap-light; do
	template="$themes/$theme/sysauth.ut"
	[ -f "$template" ] || exit 1
	case "$theme" in
	argon) button='<input type="submit" value="{{ _('"'"'Log in'"'"') }}"' ;;
	*) button='<button class="btn cbi-button-positive important">' ;;
	esac
	if ! grep -Fq 'class="wiro-community"' "$template"; then
		# Each pinned template has a single login button; show the hint above it.
		[ "$(grep -Fc "$button" "$template")" -eq 1 ] || exit 1
		line=$(grep -Fn "$button" "$template" | cut -d: -f1)
		sed -i "${line}i\\$hint" "$template"
	fi
done
