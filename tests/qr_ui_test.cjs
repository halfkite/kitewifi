// Run from the repository root with Playwright, jsqr, pngjs and Edge installed.
// --screenshots also refreshes the Windows README images using synthetic data.
const {chromium}=require('playwright');
const {PNG}=require('pngjs');
const jsQR=require('jsqr');
const path=require('node:path');
const fs=require('node:fs');
const assert=require('node:assert/strict');
const shots=process.argv.includes('--screenshots');
const capture=async (view,name)=>{
  if (shots) await view.screenshot({path:'docs/images/'+name+'.png',animations:'disabled'});
};
const readQr=buffer=>{
  const {width,height,data}=PNG.sync.read(buffer);
  return jsQR(new Uint8ClampedArray(data),width,height)?.data;
};
const demo={
  ts:1,active:true,admin:true,appVersion:'1.3.1',method:'winrt',ssid:'Kite Studio',
  config:{ssid:'Kite Studio',password:'Demo-Qr-2026',band:'5',stealth:{ipv6:true,ttl:true}},
  uplinkNic:{name:'Wi-Fi',ipv4:['10.0.0.2'],speedMbps:1200},
  traffic:{inBps:6382000,outBps:1300000,history:Array.from({length:62},(_,i)=>({
    inBps:4800000+1400000*Math.sin(i/3)+1000000*Math.cos(i*2.1),outBps:1200000+600000*Math.sin(i/5)}))},
  clients:['工作手机','客厅平板','轻薄本','备用手机'].map((name,i)=>({name,kind:['手机','平板','笔记本','手机'][i],
    mac:'02:00:00:00:00:0'+i,ip:'192.0.2.'+(80+i),icon:['phone','tablet','laptop','phone'][i],online:true,
    prio:4-i,downBps:3600000/(1+i),upBps:640000/(1+i),downMbps:i===1?20:0})),
  network:{hostPrio:3,auto:true,autoMbps:920},stealth:{ttl:'active'},dataplane:true
};
const checks=[
  ['hardware','PnP 0','Intel Wi-Fi 6E · 正常工作'],['driver','24.80.0.2','系统报告已签名'],
  ['link','Wi-Fi','信号 92% · 信道 44'],['dhcp','自动','已获取有效租约'],
  ['address','IPv4','10.0.0.2/24'],['gateway','192.0.2.1','网关响应 2 ms'],
  ['dns','系统解析','DNS 响应正常'],['internet','公网可用','HTTPS 响应校验通过'],
  ['portal','direct','未发现强制登录证据'],['proxy','代理关闭','活动隧道接口 0 个'],
  ['hotspot_stack','ICS','WlanSvc · Running'],['events','近 7 天','未读取到相关设备事件']
].map(([id,metric,detail])=>({id,metric,details:[detail],status:id==='events'?'info':'ok'}));
(async()=>{
  const browser=await chromium.launch({channel:'msedge',headless:true});
  try{
    const page=await browser.newPage({viewport:{width:1140,height:870},deviceScaleFactor:1.5,acceptDownloads:true});
    page.setDefaultTimeout(6500);
    const errors=[];
    page.on('pageerror',e=>errors.push(e.message));
    await page.addInitScript(()=>{
      window.EventSource=class { constructor(){window.stream=this;} };
      window.chrome=window.chrome||{};
      window.chrome.webview={
        addEventListener(_,fn){this.reply=fn;},
        postMessage(){this.reply({data:{campus:true,cmd:'state',current:'1',ssid:'Campus-WiFi',status:'已联网',
          profiles:['教学楼','图书馆','学生公寓'].map((name,i)=>({name,id:String(i+1),enabled:i!==2,
            kind:['srun','auto','ruijie'][i],url:'https://portal.example.org',ssid:['Campus-WiFi','Campus-Library','Campus-Dorm'][i],retry:30+i*15,hotspot:i===0})),
          logs:['09:20:18    已确认公网可用，热点已开启','09:20:16    教学楼 · 认证完成','09:20:14    已连接 Campus-WiFi']}});}
      };
    });
    await page.route('**/*',route=>{
      const url=new URL(route.request().url());
      let file=url.pathname;
      if(url.hostname!=='127.0.0.1') {errors.push('external request');return route.abort();}
      if(file==='/')file='/index.html';
      if(['/index.html','/styles.css','/app.js','/vendor/qrcodegen.js'].includes(file))
        return route.fulfill({path:path.resolve('ui'+file)});
      const data=file==='/api/elevate'?{admin:true}:file==='/api/status'?demo:file==='/api/diagnose'?{
        checks,score:100,level:'ok',verdict:'online',name:'Wi-Fi',wifi:true,dhcp:true,
        timestamp:'2026-12-20 09:21:32',pnpDeviceId:'PCI\\TEST'
      }:undefined;
      return route.fulfill({json:{ok:true,api:'6',data}});
    });
    await page.goto('http://127.0.0.1:48701/');
    await page.waitForSelector('body.hotspot-on');
    await page.waitForSelector('#adminBanner',{state:'hidden'});
    if (shots) {
      const bottom = await page.locator('.dashboard-grid').evaluate(el=>Math.ceil(el.getBoundingClientRect().bottom));
      await page.screenshot({path:'docs/images/console.png',animations:'disabled',clip:{x:0,y:0,width:1140,height:bottom+8}});
      await capture(page.locator('.devices-section'),'devices');
      await page.evaluate(()=>window.scrollTo(0,0));
    }
    const click=sel=>page.locator(sel).click();
    await click('#qrOpen');
    const qr=page.locator('#qrCanvas');
    assert.equal(readQr(await qr.screenshot()),'WIFI:T:WPA;S:Kite Studio;P:Demo-Qr-2026;;');
    await capture(page.locator('#qrDialog'),'share');
    const emit=s=>page.evaluate(data=>window.stream.onmessage({data:JSON.stringify(data)}),s);
    const special={...demo,ssid:'教室;A',config:{ssid:'教室;A',password:'abc:de,f\\g"'}};
    await emit(special);
    const expected='WIFI:T:WPA;S:教室\\;A;P:abc\\:de\\,f\\\\g\\";;';
    assert.equal(readQr(await qr.screenshot()),expected);
    await click('#qrZoom');
    assert.equal(readQr(await qr.screenshot()),expected);
    const downloaded=page.waitForEvent('download');
    await click('#qrSave');
    const png=await downloaded;
    assert.equal(png.suggestedFilename(),'kitewifi.png');
    assert.equal(readQr(fs.readFileSync(await png.path())),expected);
    await emit({...special,ssid:'Other'});
    assert.equal(await qr.isVisible(),false);
    assert.equal(await page.isDisabled('#qrSave'),true);
    await emit({...special,active:false});
    assert.match(await page.textContent('#qrHint'),/开启热点后/);
    await emit({...demo,config:{ssid:'Name',password:''}});
    assert.equal(await page.isDisabled('#qrSave'),true);
    await emit(demo);
    await click('#qrClose');
    await page.waitForFunction(()=>document.querySelector('#qrCanvas').width===0);
    await click('#themeBtn');
    await click('#qrOpen');
    assert.equal(readQr(await qr.screenshot()),'WIFI:T:WPA;S:Kite Studio;P:Demo-Qr-2026;;');
    await click('#qrClose');
    await click('#aboutOpen');
    await page.waitForSelector('#aboutDialog[open]');
    await click('#aboutClose');
    await click('[data-view=campus]');
    await page.waitForSelector('.campus-row');
    await page.setViewportSize({width:1140,height:680});
    await capture(page.locator('#viewCampus'),'campus');
    await click('#themeBtn');
    await click('[data-view=diagnose]');
    await page.waitForSelector('.diag-card');
    await page.setViewportSize({width:1140,height:798});
    await capture(page.locator('#diagGrid'),'diagnosis');
    assert.deepEqual(errors,[]);
    console.log('PASS: local decode, special characters, zoom, exported PNG, mismatch, closed hotspot, reset, dark theme and guide');
  } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1});
