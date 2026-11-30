export let data={files:{},dirs:{},modes:{},fail_path:'',fail_once:false};
export function readfile(p){return data.files[p] ?? null;}
export function writefile(p,s){if(p==data.fail_path){if(data.fail_once)data.fail_path='';return null;}data.files[p]=s;return length(s);}
export function mkdir(p,m){if(data.dirs[p])return false;data.dirs[p]=true;data.modes[p]=m;return true;}
export function rmdir(p){delete data.dirs[p];return true;}
export function unlink(p){delete data.files[p];return true;}
export function rename(a,b){if(data.files[a]==null)return false;data.files[b]=data.files[a];data.modes[b]=data.modes[a];delete data.files[a];return true;}
export function chmod(p,m){data.modes[p]=m;return true;}
export function stat(p){return data.files[p]!=null||data.dirs[p]?{type:'file'}:null;}
export function glob(p){return [];}
export function access(p,m){return data.files[p]!=null;}

export function open(p,m,perm){if(p==data.fail_path)return null;data.files[p]="";data.modes[p]=perm;return {write:s=>{data.files[p]=s;return length(s);},flush:()=>true,close:()=>true};}
