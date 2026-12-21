import {writeFileSync} from 'node:fs';
const base='http://192.168.4.1';
const password=process.env.MAGICLINK_WIFI_PASSWORD;if(!password)throw Error('Missing Wi-Fi credential');
const ws=new WebSocket('ws://192.168.4.1/api/v1/stream');
const id=await new Promise((resolve,reject)=>{const t=setTimeout(()=>reject(Error('WS timeout')),6000);ws.onopen=()=>ws.send(JSON.stringify({op:'hello',version:1}));ws.onerror=reject;ws.onmessage=e=>{const m=JSON.parse(e.data);if(m.op==='hello'){clearTimeout(t);resolve(m.connection_id);}else reject(Error(JSON.stringify(m)));};});
try{
 const r=await fetch(base+'/api/v1/network',{method:'PUT',headers:{'Content-Type':'application/json','X-MagicLink-Connection':id},body:JSON.stringify({request_id:'network-magician-'+Date.now(),sta:{enabled:true,ssid:'Magician',password}}),signal:AbortSignal.timeout(6000)});console.log('network apply',r.status);if(!r.ok)throw Error('Network configuration rejected');await r.text();
 for(let i=0;i<20;i++){await new Promise(r=>setTimeout(r,1000));try{const response=await fetch(base+'/api/v1/network',{signal:AbortSignal.timeout(2000)});const state=await response.json();if(state.sta.connected){console.log(JSON.stringify(state));writeFileSync('build/target-validation/sta-address.txt',state.sta.ip);break;}if(i===19)throw Error('STA not connected');}catch(e){if(i===19)throw e;}}
}finally{ws.close();}
