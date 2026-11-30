ccflags-y += -I$(srctree)/lib/lwip/lwip/src/include -I$(srctree)/lib/lwip/u-boot

obj-$(CONFIG_$(PHASE_)DM_ETH) += net-lwip.o
obj-$(CONFIG_CMD_DHCP) += dhcp.o
obj-$(CONFIG_DNS) += dns.o
obj-$(CONFIG_CMD_HTTPD) += httpd.o
obj-$(CONFIG_CMD_HTTPD) += httpd_page.o
obj-$(CONFIG_HTTPD_DHCP_SERVER) += httpd-dhcp.o
obj-$(CONFIG_LWIP_ICMP_SHOW_UNREACH) += icmp_unreach.o
obj-$(CONFIG_CMD_NFS) += nfs.o
obj-$(CONFIG_CMD_TFTPBOOT) += tftp.o
obj-$(CONFIG_WGET) += wget.o

# The recovery page ships minified: the readable source stays in the tree
# while the embedded copy drops comments and inter-tag whitespace. The
# minifier is deterministic and uses only the Python standard library.
$(obj)/httpd-page.min.html: $(src)/httpd-page.html FORCE
	$(call if_changed,httpd_minify)

$(obj)/httpd_page.c: $(obj)/httpd-page.min.html FORCE
	$(call if_changed,bin2c,httpd_page)

targets += httpd-page.min.html httpd_page.c

ifeq (y,$(CONFIG_WGET_BUILTIN_CACERT))
$(obj)/builtin_cacert.c: $(CONFIG_WGET_BUILTIN_CACERT_PATH:"%"=%) FORCE
	$(call if_changed,bin2c,builtin_cacert)
obj-y += builtin_cacert.o
endif
