import {data as files} from "fs";
export let data={fail_commit:'',fail_write:false,commits:[],packages:{network:{lan:{'.name':'lan','.type':'interface',proto:'static',device:'br-lan',ipaddr:'192.168.1.1'},brlan:{'.name':'brlan','.type':'device',name:'br-lan',type:'bridge',ports:['lan1','lan2','lan3']}},firewall:{lan:{'.name':'lan','.type':'zone',name:'lan',network:['lan']}},dhcp:{},igmpproxy:{},xg2010g_access:{}}};
export function cursor() {return {
 load:(path)=>{if(substr(path,0,1)!="/")return false;let parts=split(path,"/");let pkg=parts[length(parts)-1];if(!data.packages[pkg])data.packages[pkg]={};return true;},
 foreach:(pkg,type,cb)=>{for(let id,s in data.packages[pkg] || {})if(!type||s['.type']==type)cb(s);},
 get_all:(pkg,id)=>data.packages[pkg]?.[id],
 get:(pkg,id,key)=>data.packages[pkg]?.[id]?.[key],
 set:(pkg,id,key,value)=>{
  if(data.fail_write)return false;
  if(!data.packages[pkg])data.packages[pkg]={};
  if(value==null)data.packages[pkg][id]={'.name':id,'.type':key};
  else {if(!data.packages[pkg][id])return false;data.packages[pkg][id][key]=value;}return true;
 },
 delete:(pkg,id)=>{delete data.packages[pkg][id];return true;},
 commit:(pkg)=>{push(data.commits,pkg);if(pkg==data.fail_commit)return false;files.files["/etc/config/"+pkg]=sprintf("%J",data.packages[pkg]);return true;}
};}
