// Set SHARE_TEST_ADDR to an explicit private interface to run this integration test.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const {spawn}=require('node:child_process'),{once}=require('node:events');
const {chromium}=require('playwright');
const addr=process.env.SHARE_TEST_ADDR;
assert(addr,'set SHARE_TEST_ADDR');
(async()=>{
 const browser=await chromium.launch({channel:'msedge',headless:true,args:['--no-proxy-server']});
 const dir=fs.mkdtempSync(path.resolve('builds/share-test-'));
 // share_native_test extracts the exact payload linked into kitewifi.
 const helper=spawn(path.resolve('builds/kwshare.exe'),[],{windowsHide:true});
 const lines=require('node:readline').createInterface({input:helper.stdout});
 async function command(cfg){
   const next=once(lines,'line');
   helper.stdin.write(JSON.stringify(cfg)+'\n');
   return JSON.parse((await next)[0]);
 }
 try{
  const status=await command({Action:'status'});
  assert.ok(Object.hasOwn(status,'drives'),'stale embedded sharing helper');
  const rejected=await command({Action:'start',Address:'127.0.0.1/32',Mode:'all',Password:''});
  assert.match(rejected.error,/临时密码/);
  assert.ok(!rejected.status);
  fs.writeFileSync(path.join(dir,'下载样本.txt'),'kitewifi');
  fs.writeFileSync(path.join(dir,'中文 安装包 1.2.exe'),'fixture');
  fs.writeFileSync(path.join(dir,'setup-v2.exe'),'fixture');
  fs.mkdirSync(path.join(dir,'目录'));
  fs.writeFileSync(path.join(dir,'目录','video.mp4'),'sample');
  fs.mkdirSync(path.join(dir,'工作资料'));
  fs.mkdirSync(path.join(dir,'我的照片'));
  fs.writeFileSync(path.join(dir,'项目计划.pdf'),'document');
  fs.writeFileSync(path.join(dir,'文件归档.zip'),'archive');
  const page=await browser.newPage({viewport:{width:980,height:740}});
  page.setDefaultTimeout(6500);
  const errors=[];
  let localKind='absent',installClicks=0;
  page.on('pageerror',e=>errors.push(e.message));
  let last;
  await page.route('http://127.0.0.1:48000/**',async route=>{
   const req=route.request(),p=new URL(req.url()).pathname;
   if(p==='/api/installation'){
    if(req.postDataJSON().action==='install'){
     installClicks++;
     return route.fulfill({json:{error:'已取消安装'}});
    }
    return route.fulfill({json:{ok:true,kind:localKind,current:'1.6.2'}});
   }
   if(p==='/api/share'){
    const c=req.postDataJSON();
    const res=await command({Action:c.action,Address:c.address,Folder:dir,Upload:!!c.upload,Password:c.password,
     Generated:!!c.generated,IncludePassword:!!c.includePassword,DurationSeconds:c.durationSeconds});
    if(c.action==='start'&&res.status)last={Mode:c.mode,Address:c.address,Drives:c.drives,Exclude:c.exclude,Upload:!!c.upload,
     Generated:!!c.generated,IncludePassword:!!c.includePassword,DurationSeconds:c.durationSeconds,Custom:!!c.custom};
    return route.fulfill({json:{...res,last,chosen:dir,stopped:c.action==='stop'}});
   }
   if(p.startsWith('/api/'))return route.fulfill({json:{ok:true,api:'6',data:{config:{},devices:[]}}});
   if(p==='/brand.svg')return route.fulfill({path:path.resolve('android/netstack/share/brand.svg')});
   return route.fulfill({path:path.resolve('ui'+(p==='/'?'/index.html':p))});
  });
  await page.goto('http://127.0.0.1:48000/');
  await page.waitForSelector('#installBanner');
  assert.equal(await page.textContent('#installLocal'),'立即安装');
  await page.click('#installLocal');await page.waitForSelector('#installLocal:enabled');
  assert.equal(installClicks,1);
  assert(await page.isVisible('#installBanner'));
  localKind='repair';await page.reload();await page.waitForSelector('#installBanner');
  assert.equal(await page.textContent('#installLocal'),'修复安装');
  localKind='current';await page.reload();assert(!await page.isVisible('#installBanner'));
  await page.click('[data-view=files]');
  await page.waitForSelector('#fsToggle:enabled');
  assert.equal(await page.inputValue('#fsIP'),'127.0.0.1');
  assert(await page.isChecked('#fsAuto'));
  assert(!await page.isChecked('#fsInclude')&&!await page.isChecked('#fsTimed'));
  const first=await page.inputValue('#fsPass');
  assert.match(first,/^[A-Z2-9]{8}$/);
  await page.click('#fsGenerate');
  assert.notEqual(await page.inputValue('#fsPass'),first);
  await page.uncheck('#fsAuto');
  await page.selectOption('#fsMode','all');
  assert.equal(await page.isVisible('#fsSingle'),false);
  await page.click('#fsToggle');
  assert.match(await page.textContent('#fsError'),/密码/);
  await page.selectOption('#fsMode','folder');
  assert(!await page.isChecked('#fsUpload'));
  await page.selectOption('#fsAddress',addr);
  await page.fill('#fsPass','样本密码');
  await page.click('#fsToggle');
  await page.waitForSelector('#fsQr',{state:'visible'});
  const url=await page.textContent('#fsUrl');
  const local=await page.textContent('#fsLocal');
  assert.ok(local.startsWith('http://127.0.0.1:'));
  const desktop=await browser.newPage({viewport:{width:1250,height:740}});
  desktop.setDefaultTimeout(6000);
  desktop.on('pageerror',e=>errors.push(e.message));
  await desktop.goto(local);
  await desktop.fill('#password','样本密码');await desktop.click('#login button');
  await desktop.waitForSelector('#rows a');
  await desktop.mouse.move(10,10);
  await desktop.screenshot({path:'builds/share-desktop.png'});
  await desktop.click('[data-view=grid]');
  await desktop.screenshot({path:'builds/share-grid.png'});
  await desktop.click('#all');
  const [zip]=await Promise.all([desktop.waitForEvent('download'),desktop.click('#batch')]);
  assert.equal(fs.readFileSync(await zip.path()).subarray(0,2).toString(),'PK');
  await desktop.selectOption('#scope',{index:2});
  await desktop.fill('#search','video');
  await desktop.locator('#rows').getByText('video.mp4').waitFor();
  await desktop.locator('#rows .ops button').first().click();
  await desktop.getByText('打开所在目录').click();
  await desktop.click('#fav');await desktop.click('#stars');
  await desktop.locator('#rows').getByText('目录',{exact:true}).waitFor();
  await desktop.click('[data-view=details]');
  assert(url.startsWith('http://'+addr.split('/')[0]+':'));
  const guest=await browser.newPage({viewport:{width:375,height:780}});
  guest.setDefaultTimeout(6000);
  guest.on('pageerror',e=>errors.push(e.message));
  await guest.goto(url);
  for(const p of [page,guest]){
   assert(await p.evaluate(async()=>{
    const image=document.querySelector('.brand img');
    await image.decode();
    return image.naturalWidth===64&&image.src===document.querySelector('link[rel=icon]').href;
   }));
  }
  await guest.fill('#password','样本密码');await guest.click('#login button');
  await guest.getByText('只读',{exact:true}).waitFor();
  assert(!await guest.isVisible('#send'));
  assert.equal(await guest.evaluate(async()=> (await fetch('upload?name=blocked',{method:'POST',headers:{'X-Kitewifi':'1'},body:'X'})).status),403);
  const file=await guest.getAttribute('#rows a[download="下载样本.txt"]','href');
  for(const name of ['中文 安装包 1.2.exe','setup-v2.exe']){
   const link=guest.locator('#rows a[download="'+name+'"]');
   // Direct links and download managers cannot rely on the page's download attribute.
   const [item]=await Promise.all([guest.waitForEvent('download'),link.evaluate(el=>{
    const a=document.createElement('a');a.href=el.href;a.click();
   })]);
   assert.equal(item.suggestedFilename(),name);
  }
  assert.equal(await guest.evaluate(async href=>(await fetch(href,{headers:{Range:'bytes=0-3'}})).text(),file),'kite');
  await guest.screenshot({path:'builds/share-mobile.png'});
  await guest.click('#mobile');
  await guest.locator('#tree').getByText('工作资料').click();
  await guest.getByText('当前目录为空').waitFor();
  await guest.click('#prev');
  await guest.locator('#rows').getByText('目录',{exact:true}).click();
  await guest.getByText('video.mp4').waitFor();
  await guest.click('#rows .ops button');
  await guest.getByText('预览',{exact:true}).waitFor();
  await guest.click('#back');
  await guest.fill('#search','样本');
  await guest.waitForSelector('#rows a');
  assert.equal(await guest.locator('article').count(),1);
  await page.click('#fsToggle');await page.waitForSelector('#fsMode:enabled');
  for(const p of [guest,desktop])assert.equal(await p.evaluate(async()=>fetch('list').then(()=>false,()=>true)),true);
  await page.check('#fsUpload');await page.fill('#fsPass','样本密码');
  await page.click('#fsToggle');await page.waitForSelector('#fsQr');
  const newer=await page.textContent('#fsUrl');
  assert.notEqual(newer,url);
  await guest.goto(newer);await guest.fill('#password','样本密码');await guest.click('#login button');
  await guest.waitForSelector('#send');
  await guest.setInputFiles('#pick',{name:'测试.txt',mimeType:'text/plain',buffer:Buffer.from('transfer')});
  await guest.getByText(/已发送到收件箱 1/).waitFor();
  assert.equal(fs.readFileSync(path.join(dir,'kitewifi 收件箱','测试.txt'),'utf8'),'transfer');
  await page.click('#fsToggle');await page.waitForSelector('#fsMode:enabled');
  assert(await page.isChecked('#fsUpload'));
  await page.uncheck('#fsUpload');
  await page.check('#fsAuto');await page.check('#fsInclude');await page.check('#fsTimed');
  await page.selectOption('#fsDuration','custom');await page.fill('#fsMinutes','0');
  await page.click('#fsToggle');assert.match(await page.textContent('#fsError'),/1440/);
  await page.fill('#fsMinutes','1');
  const generated=await page.inputValue('#fsPass');
  await page.click('#fsToggle');await page.waitForSelector('#fsCountdown');
  const attached=await page.textContent('#fsUrl');
  assert(attached.endsWith('#pw='+generated));
  await page.evaluate(()=>{
    window.toggleChanges=0;
    new MutationObserver(records=>window.toggleChanges+=records.length).observe(document.querySelector('#fsToggle'),{attributes:true,attributeFilter:['disabled']});
  });
  await guest.goto(attached);await guest.waitForSelector('#password');
  assert.equal(await guest.inputValue('#password'),generated);
  assert(!guest.url().includes('#'));
  await guest.click('#login button');await guest.getByText('只读',{exact:true}).waitFor();
  await page.waitForResponse(r=>r.url().endsWith('/api/share')&&r.request().postDataJSON().action==='status');
  await page.evaluate(()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(()=>resolve()))));
  assert.equal(await page.evaluate(()=>window.toggleChanges),0);
  await page.click('#fsToggle');await page.waitForSelector('#fsMode:enabled');
  assert.notEqual(await page.inputValue('#fsPass'),generated);
  assert(await page.isChecked('#fsInclude'));
  await page.reload();await page.click('[data-view=files]');
  await page.waitForSelector('#fsMinutes:visible');
  assert.equal(await page.inputValue('#fsMinutes'),'1');
  assert.equal(await page.inputValue('#fsAddress'),addr);
  assert(await page.isChecked('#fsInclude'));
  assert.notEqual(await page.inputValue('#fsPass'),generated);
  await page.uncheck('#fsTimed');
  await page.screenshot({path:'builds/share-panel.png',animations:'disabled'});
  await page.selectOption('#fsAddress','127.0.0.1/32');
  await page.click('#fsToggle');
  await page.waitForSelector('#fsLocal');
  assert(!await page.isVisible('#fsQr'));
  await page.click('#fsToggle');
  assert.deepEqual(errors,[]);
  console.log('PASS: temporary folder, QR, password autofill, countdown, silent refresh, mobile browsing, range, read-only, stop, upload and reset');
 }finally{helper.stdin.end();lines.close();await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1});
