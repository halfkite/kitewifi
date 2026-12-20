// Run from the repository root with Playwright and Edge. All requests are intercepted.
const {chromium}=require('playwright');
const assert=require('node:assert/strict');
const path=require('node:path');

(async()=>{
  const browser=await chromium.launch({channel:'msedge',headless:true});
  try {
    const page=await browser.newPage({viewport:{width:980,height:880},deviceScaleFactor:1.5});
    page.setDefaultTimeout(6000);
    const errors=[],requests=[];
    page.on('pageerror',e=>errors.push(e.message));
    const nics=['Wi-Fi','Ethernet'].map((name,i)=>({
      name,description:i?'Ethernet Adapter':'Intel Wi-Fi 6E AX211',isPhysical:true,pnpDeviceId:'PCI\\MOCK'+i,
      driverVersion:'24.60.0.3',infName:'oem'+i+'.inf',status:'Up',
    }));
    const targets=nics.map(n=>({...n,id:n.pnpDeviceId}));
    const calls=endpoint=>requests.filter(r=>r.file==='/api/'+endpoint);
    let accept=false;
    page.on('dialog',d=>accept?d.accept():d.dismiss());
    await page.route('**/*',route=>{
      const request=route.request();
      let file=new URL(request.url()).pathname;
      if(file==='/') file='/index.html';
      if(['/index.html','/app.js','/styles.css','/vendor/qrcodegen.js'].includes(file))
        return route.fulfill({path:path.resolve('ui'+file)});
      const body=JSON.parse(request.postData()||'{}');
      requests.push({file,body});
      let data;
      switch(file){
        case '/api/status': data={admin:true,active:true,devices:[],config:{}};break;
        case '/api/nics': data={nics};break;
        case '/api/drivers/backups':
          data={backups:nics.map(n=>({...n,hasNetwork:true,nicName:n.name,id:n.name})),history:[]};break;
        case '/api/drivers/search':
          data={drivers:[{version:'24.80.0.2',sourceType:'official',title:'test',relation:'newer'}]};break;
        case '/api/drivers/prepare':
          data={ticket:'checked',inf:'Netwtw6e.inf',size:35414807,provider:'Intel',hardware:'PCI\\VEN_8086&DEV_51F0',up:true};break;
        case '/api/drivers/install':
          data={status:'offline',network:'portal',installedVersion:'24.80.0.2'};break;
        case '/api/diagnose': {
          const nic=targets.find(n=>n.id===body.pnpDeviceId)||targets[0];
          data={...nic,targets,wifi:nic===targets[0],dhcp:true,score:35,level:'fail',verdict:'dhcp',
            checks:['hardware','driver','link','dhcp','address','gateway','dns','internet','portal','proxy','hotspot_stack','events']
              .map(id=>({id,status:'ok',details:['<em>text</em>'],fix:id==='dhcp'?'renew_dhcp':''}))};
          break;
        }
        case '/api/diagnose/fix':data={output:'ok'};break;
      }
      return route.fulfill({json:{ok:true,api:'6',data}});
    });
    await page.goto('http://127.0.0.1:48000/');
    const click=sel=>page.locator(sel).click();
    await click('[data-view=diagnose]');
    await page.waitForSelector('.diag-card');
    assert.equal(await page.locator('.diag-card').count(),12);
    assert.equal(await page.locator('.diag-card em').count(),0);
    await page.selectOption('#diagTarget',targets[1].id);
    await page.waitForSelector('#diagSubline:has-text("Ethernet")');
    assert.equal(await page.locator('[data-fix=reconnect_wifi]').isDisabled(),true);
    await click('[data-fix=renew_dhcp]');
    assert.equal(calls('diagnose/fix').length,0);
    accept=true;
    await click('[data-fix=renew_dhcp]');
    await page.waitForSelector('#diagFixOut:visible');
    assert.equal(calls('diagnose/fix')[0].body.pnpDeviceId,targets[1].id);
    await page.waitForFunction(()=>document.querySelector('#diagHistory').children.length>=3);
    await click('[data-view=drivers]');
    await page.waitForSelector('#backupList button');
    assert.equal(await page.locator('#backupList .driver-row').count(),1);
    await click('#searchDriversBtn');
    await click('[data-drv-idx="0"]');
    await page.waitForSelector('#driverConfirmDialog[open]');
    assert.equal(calls('drivers/install').length,0);
    assert.match(await page.textContent('#dcMatch'),/Netwtw6e\.inf/);
    if (process.argv.includes('--screenshots')) {
      await page.locator('#driverConfirmDialog').screenshot({path:'docs/images/drivers.png'});
    }
    await click('#driverConfirmForm [value=cancel]');
    assert.equal(calls('drivers/install').length,0);
    await click('[data-drv-idx="0"]');
    await page.fill('#dcTimeout','29');
    await click('#dcConfirmBtn');
    assert.equal(calls('drivers/install').length,0);
    await page.fill('#dcTimeout','65');
    await click('#dcConfirmBtn');
    await page.waitForSelector('#driverResult:visible');
    const install=calls('drivers/install')[0].body;
    assert.equal(install.ticket,'checked');
    assert.equal(install.timeout,65);
    assert.equal(install.confirmed,true);
    assert.equal(install.autoRollback,true);
    assert.equal(install.pnpDeviceId,targets[0].id);
    assert.match(await page.textContent('#driverResult'),/公网未恢复.*校园网/);
    assert.deepEqual(errors,[]);
    console.log('PASS: targeted diagnostics, repair confirmation, backups, preflight, cancel, timeout, portal status');
  } finally { await browser.close(); }
})().catch(e=>{console.error(e);process.exitCode=1});
