// Run from the repository root with playwright-core and Chromium installed.
// All browser traffic is mocked. No device is needed.
const {chromium}=require('playwright-core'),assert=require('node:assert'),fs=require('fs');
(async()=>{
const b=await chromium.launch({executablePath:process.env.CHROMIUM_PATH});
try{
 const p=await b.newPage({viewport:{width:1180,height:820}});
 p.setDefaultTimeout(4500);
 let data={command:'boot',effect:'clear',status:'off',zones:{forest:true,farm:true,city:true}},ws,lights=[],posts=[],reads=0,joins=0,errors=[];
 const push=()=>ws.send(JSON.stringify(data));
 p.on('pageerror',e=>errors.push(e.message));
 await p.routeWebSocket('**/live',s=>{
   ws=s;joins++;
   ws.onMessage(msg=>{
    const q=new URLSearchParams(msg);lights.push(q.get('state'));data.effect=q.get('state');data.command=q.get('id');push();
   });
   setTimeout(push,60);
 });
 await p.route('**/*',r=>{
   let req=r.request(),url=new URL(req.url());
   if(url.pathname==='/')return r.fulfill({contentType:'text/html',body:fs.readFileSync('docs/index.html')});
   if(url.pathname==='/api/status')reads++;
   if(req.method()==='POST'){posts.push(req.postData());data.status='working'}
   return r.fulfill({json:data});
 });
 await p.goto('http://192.168.4.1/');
 await p.waitForFunction(()=>live);
 let n=reads;
 await p.waitForTimeout(2300);assert.equal(reads,n);
 await p.locator('.waterup').click();await p.waitForTimeout(200);data.status='on';push();
 await p.getByText('Stop Pump',{exact:true}).waitFor();
 await p.locator('.waterup').click();await p.waitForTimeout(200);data.status='off';push();
 await p.getByText('Bring Water Up',{exact:true}).waitFor();
 await p.evaluate(()=>result('forest1','bad'));
 await p.waitForFunction(()=>!wantedLake && S.lake==='hab',null,{timeout:6500});
 await p.locator('.res [data-act="home"]').click();
 await p.evaluate(()=>restartGame());
 await p.reload();
 await p.waitForFunction(()=>live && S.lake==='hab');
 assert.deepEqual(lights,['bloom']);
 assert.equal(data.effect,'bloom');
 await p.evaluate(()=>result('forest1','good'));await p.waitForFunction(()=>!wantedLake);
 assert.deepEqual(lights,['bloom','clear']);
 data.zones.city=false;push();await p.waitForFunction(()=>!UPSTREAM.city);
 await ws.close();await p.waitForFunction(()=>!live);await p.waitForFunction(()=>live);
 assert(reads>n);assert(joins>=2);
 assert.deepEqual(posts,['action=on','action=off']);assert.deepEqual(errors,[]);
 console.log({reads,joins,posts,lights,errors});
}finally{await b.close()}
})()
