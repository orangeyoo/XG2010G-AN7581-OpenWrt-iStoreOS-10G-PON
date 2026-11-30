#!/usr/bin/env python3
"""Compile real libuci in a temporary directory; never touch host UCI paths."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[5]
SOURCE = next(ROOT.glob('build_dir/target-*/uci-*/libuci.c')).parent
HARNESS = r'''#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "uci.h"
static void write_text(const char *p, const char *s) {
 FILE *f=fopen(p,"w"); assert(f); assert(fputs(s,f)>=0); assert(!fclose(f));
}
static const char *address(struct uci_context *c, struct uci_package *p) {
 struct uci_section *s=uci_lookup_section(c,p,"lan"); assert(s);
 return uci_lookup_option_string(c,s,"ipaddr");
}
int main(int argc,char **argv) {
 assert(argc==4); char path[4096],delta[4096];
 snprintf(path,sizeof(path),"%s/network",argv[1]);
 snprintf(delta,sizeof(delta),"%s/network",argv[2]);
 write_text(path,"config interface 'lan'\n option ipaddr '192.168.1.1'\n");
 write_text(delta,"network.lan.ipaddr='192.168.99.1'\n");
 struct uci_context *c=uci_alloc_context();assert(c);
 assert(!uci_set_confdir(c,argv[1])); assert(!uci_set_conf2dir(c,NULL));
 assert(!uci_add_delta_path(c,argv[2])); assert(!uci_set_savedir(c,argv[3]));
 struct uci_package *p=NULL; assert(!uci_load(c,"network",&p));
 assert(!strcmp(address(c,p),"192.168.99.1"));
 assert(!uci_unload(c,p)); p=NULL;
 assert(!uci_load(c,path,&p)); assert(!p->has_delta);
 assert(!strcmp(address(c,p),"192.168.1.1"));
 struct uci_ptr ptr={.p=p,.s=uci_lookup_section(c,p,"lan"),.option="proto",.value="static"};
 assert(!uci_set(c,&ptr)); assert(!uci_commit(c,&p,false));
 assert(!uci_unload(c,p)); assert(!uci_load(c,path,&p));
 assert(!strcmp(address(c,p),"192.168.1.1"));
 assert(!strcmp(uci_lookup_option_string(c,uci_lookup_section(c,p,"lan"),"proto"),"static"));
 FILE *f=fopen(delta,"r");assert(f);char line[256];assert(fgets(line,sizeof(line),f));fclose(f);
 assert(strstr(line,"192.168.99.1"));uci_free_context(c);
 puts("PASS real libuci: private savedir still sees inherited deltas; absolute load/commit ignores and preserves them");
 return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='xr-real-uci-') as tmp:
    tmp=Path(tmp); src=tmp/'src'; src.mkdir()
    for p in SOURCE.iterdir():
        if p.is_file() and p.suffix in {'.h','.c'}:
            shutil.copyfile(p,src/p.name)
    # Make the library's built-in defaults private as well, not just cursor dirs.
    header=src/'uci.h'; data=header.read_text()
    for key,name in [('UCI_CONFDIR','conf'),('UCI_SAVEDIR','default-delta'),('UCI_CONF2DIR','conf2')]:
        directory=tmp/name;directory.mkdir()
        import re
        data=re.sub(r'^#define '+key+r' .*$', '#define '+key+' "'+str(directory)+'"',data,flags=re.M)
    header.write_text(data)
    for name in ['private-stage','extra-delta']:(tmp/name).mkdir()
    (tmp/'harness.c').write_text(HARNESS)
    subprocess.run(['cc','-D_GNU_SOURCE','-std=gnu99','-O1','-I',str(src),
                    str(tmp/'harness.c'),*[str(src/n) for n in ['libuci.c','file.c','util.c','delta.c','parse.c']],
                    '-o',str(tmp/'test')],check=True)
    subprocess.run([str(tmp/'test'),str(tmp/'conf'),str(tmp/'extra-delta'),str(tmp/'private-stage')],check=True)
