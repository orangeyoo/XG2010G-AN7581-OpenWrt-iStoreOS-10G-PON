'use strict';
import { readfile, writefile, open, mkdir, unlink, rename, chmod, stat } from 'fs';
export const CONFIG='/etc/config/';
export const BACKUP='/etc/xg2010g-access-backup';
export const LOCK='/var/lock/xg2010g-access';
export const STAGE='/var/run/xg2010g-access-uci';
export const PACKAGES=['network','firewall','dhcp','igmpproxy','xg2010g_access'];
export function exists(path) { return stat(path)!=null; }
export function protected_dir(path) {
 if (!exists(path) && !mkdir(path,448)) return false;
 return chmod(path,448);
}
export function atomic(path,data) {
 let tmp=path+".xr-new";
 unlink(tmp);
 let fd=open(tmp,"wex",384);
 if (fd==null) return false;
 let ok=fd.write(data)==length(data) && fd.flush();
 if (!fd.close()) ok=false;
 if (!ok || !rename(tmp,path)) {unlink(tmp);return false;}
 return true;
}
export function snapshot() {
 let out={};
 for (let pkg in PACKAGES) {
  let content=readfile(CONFIG+pkg);
  if (content==null && exists(CONFIG+pkg)) return null;
  out[pkg]=content;
 }
 return out;
}
export function restore(files) {
 if (type(files)!='object' || length(keys(files))!=length(PACKAGES)) return false;
 for (let key in keys(files)) if (index(PACKAGES,key)<0 || (files[key]!=null && type(files[key])!='string')) return false;
 let ok=true;
 for (let pkg in PACKAGES) {
  if (files[pkg]==null) { if (exists(CONFIG+pkg) && !unlink(CONFIG+pkg)) ok=false; }
  else if (!atomic(CONFIG+pkg,files[pkg])) ok=false;
  if (readfile(CONFIG+pkg)!=files[pkg]) ok=false;
 }
 return ok;
}
export function recover() {
 let content=readfile(BACKUP+'/pending.json');
 if (content==null) return !exists(BACKUP+'/pending.json');
 let saved;try {saved=json(content);}catch(e){return false;}
 if (!restore(saved)) return false;
 return unlink(BACKUP+'/pending.json');
}
