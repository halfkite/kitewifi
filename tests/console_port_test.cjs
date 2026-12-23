// Windows integration test. Use a separate instance, private data and a random port.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const net = require('node:net');
const path = require('node:path');
const {spawn} = require('node:child_process');
const {once} = require('node:events');
const {setTimeout: delay} = require('node:timers/promises');

async function run(conflict) {
  const host = '127.0.0.1';
  const blocker = net.createServer(socket => socket.destroy());
  blocker.listen(0,host);
  await once(blocker,'listening');
  const requested = blocker.address().port;
  if (!conflict) blocker.close();
  const root = fs.mkdtempSync(path.resolve('builds/console-test-'));
  const data = path.join(root,'data');
  const env = {...process.env,KWIFI_DATA:data,KWIFI_PORT:String(requested)};
  const exe = path.resolve('kitewifi.exe');
  const app = spawn(exe,['--tray'],{env,windowsHide:true,stdio:'ignore'});
  const exited = once(app,'exit');
  let origin;
  try {
    const log = path.join(data,'kwifi.log');
    let bound;
    for(let i=0;i<100&&!bound;i++){
      await delay(100);
      if(fs.existsSync(log)) bound=fs.readFileSync(log,'utf8').match(/bound=(\d+)/)?.[1];
    }
    assert(Number(bound)>0,'console did not start');
    assert.equal(Number(bound)!==requested,conflict);
    const url = 'http://'+host+':'+bound;
    const get = (route,opts={})=>fetch(url+route,{...opts,signal:AbortSignal.timeout(4000)});
    assert.equal((await (await get('/api/health')).json()).pid,app.pid);
    origin=url;
    const installStatus=await (await get('/api/installation',{method:'POST',headers:{Origin:url,'Content-Type':'application/json'},body:'{"action":"status"}'})).json();
    assert.equal(installStatus.current,fs.readFileSync('VERSION','utf8').trim());
    assert(['absent','older','repair','current','newer'].includes(installStatus.kind));
    assert.equal((await get('/api/installation')).status,400);
    console.log('Installation status:',installStatus.kind,installStatus.installedVersion);
    const icon=await get('/brand.svg');
    assert.equal(icon.headers.get('content-type'),'image/svg+xml');
    assert.equal(await icon.text(),fs.readFileSync('android/netstack/share/brand.svg','utf8'));
    for (const [file,marker] of [['/','id="fsToggle"'],['/app.js','fileCommand'],['/styles.css','#fsConfig']]){
      const response = await get(file);
      assert.equal(response.status,200);
      assert((await response.text()).includes(marker));
    }
    const response=await get('/api/share',{method:'POST',headers:{Origin:url,'Content-Type':'application/json'},body:'{"action":"status"}'});
    assert.equal((await response.json()).ok,true);
    if(process.env.CONSOLE_BROWSER_TEST==='1'){
      const browser=await require('playwright').chromium.launch({channel:'msedge',headless:true,args:['--no-proxy-server']});
      try{
        const page=await browser.newPage();
        const errors=[];
        page.on('pageerror',e=>errors.push(e.message));
        page.setDefaultTimeout(8000);
        await page.goto(origin,{waitUntil:'domcontentloaded'});
        if(['older','absent','repair'].includes(installStatus.kind)){
          await page.waitForSelector('#installBanner');
          assert.equal(await page.textContent('#installLocal'),{older:'更新安装',absent:'立即安装',repair:'修复安装'}[installStatus.kind]);
          await page.screenshot({path:path.resolve('builds/install-banner.png')});
          await page.click('#localInstallLater');
          assert(!await page.isVisible('#installBanner'));
        }
        await page.click('[data-view=files]');
        await page.waitForSelector('#fsToggle:enabled');
        await page.waitForFunction(()=>document.querySelector('#fsAddress').options.length>0);
        assert.equal(await page.textContent('#fsToggle'),'开启分享');
        assert.deepEqual(errors,[]);
        console.log('PASS: Edge loaded real console and opened sharing panel');
      }finally{await browser.close();}
    }
    console.log('PASS: console assets, health and share status',requested,'->',bound);
  } finally {
    if(blocker.listening)blocker.close();
    if(origin){
      await fetch(origin+'/api/quit',{method:'POST',body:'{"stopHotspot":false}',signal:AbortSignal.timeout(4000)});
    }else if(app.exitCode===null)fs.writeFileSync(path.join(data,'.quit'),'');
    await Promise.race([exited,delay(6000,undefined,{ref:false})]);
    assert.notEqual(app.exitCode,null,'test instance did not quit');
  }
  await assert.rejects(fetch(origin+'/api/health',{signal:AbortSignal.timeout(1500)}),
    err=>err.cause?.code==='ECONNREFUSED');
}
run(true).then(()=>run(false)).catch(err=>{console.error(err);process.exitCode=1;});
