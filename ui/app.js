const $ = (sel) => document.querySelector(sel);

const el = {
  statusDot: $('#statusDot'),
  statusText: $('#statusText'),
  ssidTitle: $('#ssidTitle'),
  methodText: $('#methodText'),
  powerBtn: $('#powerBtn'),
  powerLabel: $('#powerLabel'),
  restartBtn: $('#restartBtn'),
  themeBtn: $('#themeBtn'),
  adminBadge: $('#adminBadge'),
  dpBadge: $('#dpBadge'),
  kvSsid: $('#kvSsid'),
  kvPass: $('#kvPass'),
  kvBand: $('#kvBand'),
  kvUplink: $('#kvUplink'),
  devices: $('#devices'),
  devicesEmpty: $('#devicesEmpty'),
  deviceCount: $('#deviceCount'),
  blacklist: $('#blacklist'),
  blacklistEmpty: $('#blacklistEmpty'),
  blackCount: $('#blackCount'),
  tabDevicesBtn: $('#tabDevicesBtn'),
  tabBlackBtn: $('#tabBlackBtn'),
  tabDevicesPanel: $('#tabDevicesPanel'),
  tabBlackPanel: $('#tabBlackPanel'),
  rateDown: $('#rateDown'),
  rateUp: $('#rateUp'),
  chart: $('#chart'),
  log: $('#log'),
  logCount: $('#logCount'),
  logToggleBtn: $('#logToggleBtn'),
  logToggleLabel: $('#logToggleLabel'),
  logPanel: $('#logPanel'),
  tIpv6: $('#tIpv6'),
  tMcast: $('#tMcast'),
  tTtl: $('#tTtl'),
  tAutostart: $('#tAutostart'),
  tAutoHotspot: $('#tAutoHotspot'),
  tOfflineHotspot: $('#tOfflineHotspot'),
  autostartBadge: $('#autostartBadge'),
  autostartActionBox: $('#autostartActionBox'),
  autostartActionMsg: $('#autostartActionMsg'),
  autostartActionBtn: $('#autostartActionBtn'),
  asMethod: $('#asMethod'),
  asBehavior: $('#asBehavior'),
  asPrompts: $('#asPrompts'),
  permState: $('#permState'),
  autostartHint: $('#autostartHint'),
  adminBanner: $('#adminBanner'),
  elevateBtn: $('#elevateBtn'),
  ttlTag: $('#ttlTag'),
  totalMbps: $('#totalMbps'),
  hostPrio: $('#hostPrio'),
  policyHint: $('#policyHint'),
  toast: $('#toast'),
  netDialog: $('#netDialog'),
  deviceDialog: $('#deviceDialog'),
  dAlias: $('#dAlias'),
  dNote: $('#dNote'),
  dHint: $('#dHint'),
  doctorDialog: $('#doctorDialog'),
  doctorOut: $('#doctorOut'),
  doctorCopy: $('#doctorCopy'),
  topVer: $('#topVer'),
};

let status = null;
let busy = false;
let editingMac = null;
let activeTab = 'devices';
let showPass = false;

const BAND_LABEL = { auto: '自动', '2.4': '2.4 GHz', '5': '5 GHz' };
const PRIO_LABEL = { 1: 'P1 · 最高', 2: 'P2', 3: 'P3 · 默认', 4: 'P4', 5: 'P5 · 最低' };
const APP_VERSION = '6';

function showStaleBanner(show) {
  const b = document.getElementById('staleBanner');
  if (b) b.hidden = !show;
}

async function checkBackend() {
  try {
    const r = await fetch('/api/health', { cache: 'no-store' }).then((x) => x.json());
    const stale = (r.api || r.version) !== APP_VERSION;
    showStaleBanner(stale);
    return !stale;
  } catch {
    showStaleBanner(true);
    return false;
  }
}

function fmtRate(bps) {
  if (!bps || bps < 1) return '0 B/s';
  const units = ['B/s', 'KB/s', 'MB/s', 'GB/s'];
  let i = 0;
  let v = bps;
  while (v >= 1024 && i < units.length - 1) { v /= 1024; i++; }
  return `${v >= 100 ? Math.round(v) : v.toFixed(1)} ${units[i]}`;
}

function fmtMbps(mbps) {
  return mbps ? `${mbps} Mbps` : '不限';
}

function toast(msg, isError = false) {
  el.toast.textContent = msg;
  el.toast.className = 'toast' + (isError ? ' err' : '');
  el.toast.hidden = false;
  clearTimeout(toast._t);
  toast._t = setTimeout(() => { el.toast.hidden = true; }, 3200);
}

async function api(path, options) {
  const res = await fetch(path, { headers: { 'Content-Type': 'application/json' }, ...options });
  const data = await res.json().catch(() => ({}));
  if (data && data.error === 'unknown endpoint') {
    showStaleBanner(true);
    toast('服务端还是旧版本，请重启「kitewifi 服务」窗口', true);
  }
  return data;
}

// Local installation is independent of online release checks.
(()=>{
  const banner=$('#installBanner'),button=$('#installLocal'),later=$('#localInstallLater');
  const title=$('#installTitle'),detail=$('#installDetail');
  let active=false,dismissed=false,waiting=false;
  async function refresh(action='status'){
    if(active||dismissed)return;
    active=true;
    button.disabled=true;
    try{
      const s=await api('/api/installation',{method:'POST',body:JSON.stringify({action})});
      if(s.error)throw Error(s.error);
      waiting=!!s.busy;
      if(!waiting&&!['absent','older','repair'].includes(s.kind)){
        banner.hidden=true;
        return;
      }
      if(waiting){
        title.textContent='安装向导已打开';
        detail.textContent='完成安装后可切换到安装版。取消安装后仍可继续使用当前程序。';
        button.textContent='等待安装';
      }else if(s.kind==='older'){
        title.textContent='本机安装的版本较旧';
        detail.textContent='已安装 '+s.installedVersion+'，当前运行 '+s.current+'。可直接更新并保留配置，无需重新下载。';
        button.textContent='更新安装';
      }else if(s.kind==='repair'){
        title.textContent='本机安装不完整';
        detail.textContent='可以使用当前程序修复安装，保留已有配置。';
        button.textContent='修复安装';
      }else{
        title.textContent='正在使用便携版 '+s.current;
        detail.textContent='可以直接使用。安装后可创建桌面快捷方式，并设置开机自启。';
        button.textContent='立即安装';
      }
      banner.hidden=false;
    }catch(e){
      if(action==='install')toast(e.message,true);
      else console.warn('无法读取本机安装状态',e);
    }finally{
      active=false;
      button.disabled=waiting;
      later.disabled=waiting;
      if(waiting)setTimeout(()=>refresh(),1500);
    }
  }
  later.onclick=()=>{dismissed=true;banner.hidden=true;};
  button.onclick=()=>{
    if(fileActive&&!confirm('切换到安装版会中断本次文件分享。继续打开安装向导？'))return;
    refresh('install');
  };
  refresh();
})();

// ---------------- tabs & log toggle ----------------

function switchTab(tab) {
  activeTab = tab;
  const isDevices = tab === 'devices';
  el.tabDevicesBtn.classList.toggle('active', isDevices);
  el.tabDevicesBtn.setAttribute('aria-selected', String(isDevices));
  el.tabBlackBtn.classList.toggle('active', !isDevices);
  el.tabBlackBtn.setAttribute('aria-selected', String(!isDevices));
  el.tabDevicesPanel.hidden = !isDevices;
  el.tabBlackPanel.hidden = isDevices;
}

el.tabDevicesBtn.addEventListener('click', () => switchTab('devices'));
el.tabBlackBtn.addEventListener('click', () => switchTab('blacklist'));

el.logToggleBtn.addEventListener('click', () => {
  const open = el.logPanel.hidden;
  el.logPanel.hidden = !open;
  el.logToggleBtn.setAttribute('aria-expanded', String(open));
  el.logToggleLabel.textContent = open ? '收起' : '展开';
  if (open) el.log.scrollTop = el.log.scrollHeight;
});

el.kvPass.style.cursor = 'pointer';
el.kvPass.title = '点击切换明文显示';
el.kvPass.addEventListener('click', () => {
  showPass = !showPass;
  if (status) renderPassword();
});

function renderPassword() {
  const pw = status?.config?.password || '';
  if (!pw) {
    el.kvPass.textContent = '—';
  } else {
    el.kvPass.textContent = showPass ? pw : '•'.repeat(Math.min(12, pw.length));
  }
}

// ---------------- devices ----------------

function createDeviceCard(c) {
  const card = document.createElement('div');
  card.className = 'device-card';
  card.dataset.mac = c.mac;
  card.innerHTML = `
    <div class="device-top">
      <div class="avatar js-avatar">·</div>
      <div class="device-id">
        <div class="device-name-row">
          <span class="js-name">—</span>
          <span class="pill js-pill">在线</span>
        </div>
        <div class="device-sub">
          <span class="js-rate mono-num"></span>
          <span class="js-kind"></span>
        </div>
      </div>
      <div class="device-actions">
        <button class="icon-btn" data-act="edit" type="button" title="改名 / 备注">
          <svg viewBox="0 0 24 24" width="14" height="14" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
            <path d="M4 20h4l10-10-4-4L4 16v4z"/><path d="M13.5 6.5l4 4"/>
          </svg>
        </button>
        <button class="icon-btn" data-act="del" type="button" title="删除这条记录" hidden>
          <svg viewBox="0 0 24 24" width="14" height="14" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
            <path d="M4 7h16M9 7V5h6v2M6 7l1 13h10l1-13"/>
          </svg>
        </button>
        <button class="icon-btn danger" data-act="block" type="button" title="封禁 / 解封">
          <svg viewBox="0 0 24 24" width="14" height="14" fill="none" stroke="currentColor" stroke-width="1.8">
            <circle cx="12" cy="12" r="9"/><path d="M6 6l12 12"/>
          </svg>
        </button>
      </div>
    </div>

    <div class="device-meta-bar mono-text">
      <span class="js-ip"></span>
      <span class="js-mac"></span>
      <span class="js-note"></span>
      <span class="js-drops" hidden></span>
      <button class="js-merge chip-link" type="button" hidden></button>
    </div>

    <div class="limits-grid">
      <div class="limit-cell">
        <span class="limit-label">下载</span>
        <input type="checkbox" class="switch mini" data-toggle="down" title="开启/关闭下载限速" />
        <span class="num-input"><input type="number" min="0" step="0.5" inputmode="decimal" data-dir="down" placeholder="不限" /><em>M</em></span>
      </div>
      <div class="limit-cell">
        <span class="limit-label">上传</span>
        <input type="checkbox" class="switch mini" data-toggle="up" title="开启/关闭上传限速" />
        <span class="num-input"><input type="number" min="0" step="0.5" inputmode="decimal" data-dir="up" placeholder="不限" /><em>M</em></span>
      </div>
      <label class="limit-cell limit-cell-prio">
        <span class="limit-label">优先级</span>
        <select data-role="prio">
          <option value="1">P1 · 最高</option>
          <option value="2">P2</option>
          <option value="3">P3 · 默认</option>
          <option value="4">P4</option>
          <option value="5">P5 · 最低</option>
        </select>
      </label>
    </div>`;

  card.querySelector('[data-act="edit"]').addEventListener('click', () => openDeviceDialog(card.dataset.mac));

  card.querySelector('[data-act="del"]').addEventListener('click', async () => {
    if (!confirm('删除这条设备记录？它的备注、限速、封禁状态会一起清掉。')) return;
    const r = await api('/api/device/delete', {
      method: 'POST',
      body: JSON.stringify({ mac: card.dataset.mac }),
    });
    if (!r.ok) toast(r.error || '删除失败', true);
    else {
      toast('已删除记录');
      card.remove();
    }
  });

  const blockBtn = card.querySelector('[data-act="block"]');
  blockBtn.addEventListener('click', async () => {
    if (blockBtn.disabled) return;
    const cur = (status?.clients || []).find((x) => x.mac === card.dataset.mac);
    const want = !cur?.blocked;
    blockBtn.disabled = true;
    try {
      const r = await api('/api/device', {
        method: 'POST',
        body: JSON.stringify({ mac: card.dataset.mac, blocked: want }),
      });
      if (!r.ok) {
        toast(r.error || '操作失败', true);
        pollNow();
      } else {
        if (cur) {
          cur.blocked = Boolean(r.data.blocked);
          if (!cur.blocked) cur.drops = 0;
          render(status);
        }
        toast(r.data.blocked ? '已封禁该设备' : '已解封');
        pollNow();
      }
    } catch (e) {
      toast(e.message, true);
    } finally {
      blockBtn.disabled = false;
    }
  });

  const downInput = card.querySelector('[data-dir="down"]');
  const upInput = card.querySelector('[data-dir="up"]');
  const downToggle = card.querySelector('[data-toggle="down"]');
  const upToggle = card.querySelector('[data-toggle="up"]');

  const applyDir = async (dir, val) => {
    const body = { mac: card.dataset.mac };
    body[dir === 'down' ? 'downMbps' : 'upMbps'] = val;
    card.dataset.pendingUntil = String(Date.now() + 3000);
    const r = await api('/api/device', { method: 'POST', body: JSON.stringify(body) });
    if (!r.ok) {
      toast(r.error || '保存失败', true);
      return false;
    }
    const label = dir === 'down' ? '下载' : '上传';
    toast(val > 0 ? `${label}限速已开启：${fmtMbps(val)}` : `${label}限速已关闭`);
    if (r.warning) toast(r.warning, true);
    return true;
  };

  const wire = (dir, input, toggle) => {
    toggle.addEventListener('change', async () => {
      if (toggle.checked) {
        let v = Number(input.value) || 0;
        if (v <= 0) {
          v = Number(input.dataset.last) || 10;
          input.value = v;
        }
        input.dataset.last = v;
        const ok = await applyDir(dir, v);
        if (!ok) toggle.checked = false;
      } else {
        if (Number(input.value) > 0) input.dataset.last = input.value;
        const ok = await applyDir(dir, 0);
        if (!ok) toggle.checked = true;
      }
    });

    const commit = async () => {
      const v = Math.max(0, Number(input.value) || 0);
      if (v > 0) input.dataset.last = v;
      toggle.checked = v > 0;
      await applyDir(dir, v);
    };

    input.addEventListener('change', () => {
      if (toggle.checked || Number(input.value) > 0) commit();
    });
    input.addEventListener('keydown', (e) => {
      if (e.key === 'Enter') { e.preventDefault(); commit(); }
    });
  };

  wire('down', downInput, downToggle);
  wire('up', upInput, upToggle);

  card.querySelector('[data-role="prio"]').addEventListener('change', async (e) => {
    const r = await api('/api/device', {
      method: 'POST',
      body: JSON.stringify({ mac: card.dataset.mac, prio: Number(e.target.value) }),
    });
    if (!r.ok) toast(r.error || '保存失败', true);
    else {
      toast(`优先级 ${PRIO_LABEL[e.target.value]}`);
      if (r.warning) toast(r.warning, true);
    }
  });

  el.devices.appendChild(card);
  return card;
}

function timeAgo(ts) {
  if (!ts) return '';
  const s = Math.max(0, Math.floor((Date.now() - ts) / 1000));
  if (s < 60) return '刚刚';
  if (s < 3600) return `${Math.floor(s / 60)} 分钟前`;
  if (s < 86400) return `${Math.floor(s / 3600)} 小时前`;
  return `${Math.floor(s / 86400)} 天前`;
}

function deviceAvatarHtml(icon, name) {
  switch (icon) {
    case 'phone':
      return `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><rect x="7" y="2" width="10" height="20" rx="2"/><path d="M11 18h2"/></svg>`;
    case 'tablet':
      return `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><rect x="4" y="3" width="16" height="18" rx="2"/><path d="M11 17h2"/></svg>`;
    case 'laptop':
      return `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><rect x="4" y="4" width="16" height="11" rx="2"/><path d="M2 19h20"/></svg>`;
    case 'console':
      return `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><rect x="2" y="7" width="20" height="10" rx="4"/><path d="M7 10v4M5 12h4M16 11h.01M18 13h.01"/></svg>`;
    default:
      return (name || '?').slice(0, 1).toUpperCase();
  }
}

function updateDeviceCard(card, c) {
  const offline = c.online === false;
  card.classList.toggle('blocked', Boolean(c.blocked));
  card.classList.toggle('offline', offline);
  const avatar = card.querySelector('.js-avatar');
  if (c.icon && c.icon !== 'device') {
    avatar.innerHTML = deviceAvatarHtml(c.icon, c.name);
  } else {
    avatar.textContent = (c.name || '?').slice(0, 1).toUpperCase();
  }
  card.querySelector('.js-name').textContent = c.name || '未知设备';
  card.querySelector('.js-kind').textContent =
    [c.kind && c.kind !== c.name ? c.kind : '', c.model && c.model !== c.name ? c.model : ''].filter(Boolean).join(' · ');
  card.querySelector('.js-ip').textContent = c.ip || '—';
  card.querySelector('.js-mac').textContent = c.mac.toUpperCase() + (c.randomMac ? ' (随机)' : '');

  const pill = card.querySelector('.js-pill');
  pill.textContent = offline ? (c.blocked ? '已封禁 · 离线' : '离线') : c.blocked ? '已封禁' : '在线';
  pill.className = 'pill js-pill ' + (c.blocked ? 'off' : offline ? 'muted' : 'on');
  card.querySelector('[data-act="block"]').classList.toggle('active', Boolean(c.blocked));

  const note = card.querySelector('.js-note');
  note.textContent = c.note ? `备注: ${c.note}` : '';
  note.title = c.note || '';

  const dropEl = card.querySelector('.js-drops');
  if (dropEl) {
    const drops = Number(c.drops || 0);
    if (c.blocked) {
      dropEl.hidden = false;
      dropEl.textContent = drops > 0
        ? `已拦截 ${drops.toLocaleString()} 包`
        : '尚未拦截到流量';
      dropEl.classList.toggle('warn-text', drops === 0);
    } else {
      dropEl.hidden = true;
    }
  }

  card.querySelector('[data-act="del"]').hidden = c.online !== false;

  const mergeBtn = card.querySelector('.js-merge');
  const sibling = findSibling(c);
  if (c.randomMac && sibling) {
    mergeBtn.hidden = false;
    mergeBtn.textContent = `合并到 ${sibling.name}`;
    mergeBtn.title = `把 ${c.mac} 归到 ${sibling.mac}，共用同一套限速和封禁`;
    mergeBtn.onclick = async (e) => {
      e.stopPropagation();
      const r = await api('/api/device/link', {
        method: 'POST',
        body: JSON.stringify({ mac: c.mac, aliasTo: sibling.mac }),
      });
      if (!r.ok) toast(r.error || '合并失败', true);
      else toast(`已合并到 ${sibling.name}`);
    };
  } else if (c.mergedCount > 0) {
    mergeBtn.hidden = false;
    mergeBtn.textContent = `+${c.mergedCount} 随机地址`;
    mergeBtn.title = '这些随机 MAC 共用本设备的限速和封禁';
    mergeBtn.onclick = async (e) => {
      e.stopPropagation();
      if (!confirm('拆开这些随机地址？')) return;
      for (const x of (status?.clients || []).filter((v) => v.aliasTo === c.mac)) {
        await api('/api/device/link', { method: 'POST', body: JSON.stringify({ mac: x.mac, aliasTo: '' }) });
      }
      toast('已拆开');
    };
  } else {
    mergeBtn.hidden = true;
  }

  const rate = card.querySelector('.js-rate');
  if (offline) {
    rate.textContent = c.lastSeen ? `最后在线 ${timeAgo(c.lastSeen)}` : '离线';
  } else {
    rate.textContent = c.downBps !== undefined ? `↓ ${fmtRate(c.downBps)} · ↑ ${fmtRate(c.upBps)}` : '在线';
  }

  const down = card.querySelector('[data-dir="down"]');
  const up = card.querySelector('[data-dir="up"]');
  const prio = card.querySelector('[data-role="prio"]');
  const downT = card.querySelector('[data-toggle="down"]');
  const upT = card.querySelector('[data-toggle="up"]');

  const pending = Number(card.dataset.pendingUntil || 0) > Date.now();
  if (!pending) {
    if (document.activeElement !== down) down.value = c.downMbps || '';
    if (document.activeElement !== up) up.value = c.upMbps || '';
    if (document.activeElement !== downT) downT.checked = (c.downMbps || 0) > 0;
    if (document.activeElement !== upT) upT.checked = (c.upMbps || 0) > 0;
  }
  if (document.activeElement !== prio) prio.value = String(c.prio || 3);
}

function createBlackCard(c) {
  const card = document.createElement('div');
  card.className = 'device-card black-card';
  card.dataset.mac = c.mac;
  card.innerHTML = `
    <div class="device-top" style="flex:1">
      <div class="avatar js-avatar">·</div>
      <div class="device-id">
        <div class="device-name-row">
          <span class="js-name">—</span>
          <span class="pill off">已封禁</span>
        </div>
        <div class="device-sub mono-text">
          <span class="js-ip"></span>
          <span class="js-mac"></span>
          <span class="js-seen"></span>
        </div>
      </div>
    </div>
    <div class="device-actions">
      <button class="ghost-btn small" data-act="unblock" type="button">解封</button>
    </div>`;

  const unblockBtn = card.querySelector('[data-act="unblock"]');
  unblockBtn.addEventListener('click', async () => {
    if (unblockBtn.disabled) return;
    unblockBtn.disabled = true;
    try {
      const r = await api('/api/device', {
        method: 'POST',
        body: JSON.stringify({ mac: card.dataset.mac, blocked: false }),
      });
      if (!r.ok) {
        toast(r.error || '解封失败', true);
      } else {
        const cur = (status?.clients || []).find((x) => x.mac === card.dataset.mac);
        if (cur) {
          cur.blocked = false;
          cur.drops = 0;
          render(status);
        }
        toast('已解封');
        if (r.warning) toast(r.warning, true);
        pollNow();
      }
    } catch (e) {
      toast(e.message, true);
    } finally {
      unblockBtn.disabled = false;
    }
  });

  el.blacklist.appendChild(card);
  return card;
}

function updateBlackCard(card, c) {
  const avatar = card.querySelector('.js-avatar');
  if (c.icon && c.icon !== 'device') {
    avatar.innerHTML = deviceAvatarHtml(c.icon, c.name);
  } else {
    avatar.textContent = (c.name || '?').slice(0, 1).toUpperCase();
  }
  card.querySelector('.js-name').textContent = c.name || '未知设备';
  card.querySelector('.js-ip').textContent = c.ip || '无 IP';
  card.querySelector('.js-mac').textContent = c.mac.toUpperCase();
  const seen = card.querySelector('.js-seen');
  let text = c.online === false
    ? (c.lastSeen ? `最后在线 ${timeAgo(c.lastSeen)}` : '离线')
    : '在线';
  if (c.online !== false) {
    const drops = Number(c.drops || 0);
    text += drops > 0 ? ` · 已拦截 ${drops.toLocaleString()} 包` : ' · 尚未拦截到流量';
  }
  seen.textContent = text;
}

function renderBlacklist(list) {
  el.blackCount.textContent = String(list.length);
  el.blacklistEmpty.hidden = list.length > 0;

  const seen = new Set();
  for (const c of list) {
    seen.add(c.mac);
    let card = el.blacklist.querySelector(`[data-mac="${c.mac}"]`);
    if (!card) card = createBlackCard(c);
    updateBlackCard(card, c);
  }
  for (const card of [...el.blacklist.children]) {
    if (!seen.has(card.dataset.mac)) card.remove();
  }
}

function findSibling(c) {
  const all = status?.clients || [];
  if (!c.randomMac || !c.hostname) return null;
  const h = c.hostname.toLowerCase();
  return all.find((x) =>
    x.mac !== c.mac && !x.aliasTo && !x.randomMac &&
    x.hostname && x.hostname.toLowerCase() === h
  ) || null;
}

function renderDevices(all) {
  const mergedBy = {};
  for (const c of all) if (c.aliasTo) mergedBy[c.aliasTo] = (mergedBy[c.aliasTo] || 0) + 1;
  const list = all.filter((c) => !c.aliasTo).map((c) => ({ ...c, mergedCount: mergedBy[c.mac] || 0 }));
  const blocked = list.filter((c) => c.blocked);

  const onlineCount = list.filter((c) => c.online !== false).length;
  el.deviceCount.textContent = onlineCount === list.length ? `${list.length}` : `${onlineCount}/${list.length}`;
  el.devicesEmpty.hidden = list.length > 0;

  const seen = new Set();
  for (const c of list) {
    seen.add(c.mac);
    let card = el.devices.querySelector(`[data-mac="${c.mac}"]`);
    if (!card) card = createDeviceCard(c);
    updateDeviceCard(card, c);
  }
  for (const card of [...el.devices.children]) {
    if (!seen.has(card.dataset.mac)) card.remove();
  }

  renderBlacklist(blocked);
}

function openDeviceDialog(mac) {
  const c = (status?.clients || []).find((x) => x.mac === mac);
  if (!c) return;
  editingMac = mac;
  el.dAlias.value = c.alias || '';
  el.dNote.value = c.note || '';
  el.dHint.textContent = `${c.kind || '未知设备'} · ${c.ip || '—'} · ${c.mac.toUpperCase()}`;
  el.deviceDialog.showModal();
}

$('#deviceForm').addEventListener('submit', async (e) => {
  if (e.submitter?.value !== 'save') return;
  e.preventDefault();
  const r = await api('/api/device', {
    method: 'POST',
    body: JSON.stringify({ mac: editingMac, alias: el.dAlias.value, note: el.dNote.value }),
  });
  el.deviceDialog.close();
  if (!r.ok) toast(r.error || '保存失败', true);
  else toast('已保存');
});

// ---------------- chart / logs ----------------

function renderChart(history) {
  const canvas = el.chart;
  if (!canvas) return;
  const dpr = window.devicePixelRatio || 1;
  const w = canvas.clientWidth || 300;
  const h = 84;
  if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
    canvas.width = Math.round(w * dpr);
    canvas.height = Math.round(h * dpr);
  }
  const ctx = canvas.getContext('2d');
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, w, h);

  const dark = document.documentElement.dataset.theme === 'dark';
  const gridColor = dark ? 'rgba(255,255,255,0.06)' : 'rgba(16,24,40,0.06)';
  const downStroke = dark ? '#3B82F6' : '#2563EB';
  const downFill = dark ? 'rgba(59,130,246,0.14)' : 'rgba(37,99,235,0.10)';
  const upStroke = dark ? '#14B8A6' : '#0D9488';
  const upFill = dark ? 'rgba(20,184,166,0.12)' : 'rgba(13,148,136,0.08)';

  // subtle horizontal grid lines
  ctx.strokeStyle = gridColor;
  ctx.lineWidth = 1;
  for (const frac of [0.33, 0.66]) {
    const gy = Math.round(h * frac) + 0.5;
    ctx.beginPath();
    ctx.moveTo(0, gy);
    ctx.lineTo(w, gy);
    ctx.stroke();
  }

  const data = history || [];
  if (data.length < 2) return;
  const max = Math.max(1024, ...data.map((d) => Math.max(d.inBps, d.outBps)));

  const drawSeries = (key, stroke, fill) => {
    ctx.beginPath();
    data.forEach((d, i) => {
      const x = (i / (data.length - 1)) * w;
      const y = h - (d[key] / max) * (h - 10) - 4;
      i ? ctx.lineTo(x, y) : ctx.moveTo(x, y);
    });
    ctx.strokeStyle = stroke;
    ctx.lineWidth = 2;
    ctx.lineJoin = 'round';
    ctx.stroke();

    ctx.lineTo(w, h);
    ctx.lineTo(0, h);
    ctx.closePath();
    ctx.fillStyle = fill;
    ctx.fill();
  };

  drawSeries('inBps', downStroke, downFill);
  drawSeries('outBps', upStroke, upFill);
}

function renderLogs(logs) {
  const items = (logs || []).slice(-50);
  if (el.logCount) el.logCount.textContent = String(items.length);
  el.log.textContent = items
    .map((l) => `[${new Date(l.t).toLocaleTimeString('zh-CN', { hour12: false })}] ${l.message}`)
    .join('\n');
  if (!el.logPanel.hidden) el.log.scrollTop = el.log.scrollHeight;
}

// ---------------- render ----------------

// Only the hotspot config belongs in a Wi-Fi join code. Never send it to a QR service.
const qrDialog = $('#qrDialog');
const qrCanvas = $('#qrCanvas');
let qrLast = '';

function wifiPayload(ssid, password) {
  if (!ssid?.trim() || new TextEncoder().encode(ssid).length > 32)
    throw Error('请检查热点名称，长度上限为 32 字节。');
  if (typeof password !== 'string' || password.length < 8 || password.length > 63)
    throw Error('请先在网络配置中设置 8–63 位热点密码。');
  if (/[\x00-\x1f\x7f-\x9f]/.test(ssid + password)) throw Error('热点信息包含控制字符。');
  const escape = value => value.replace(/[\\;,":]/g, '\\$&');
  return 'WIFI:T:WPA;S:' + escape(ssid) + ';P:' + escape(password) + ';;';
}

function refreshQr() {
  if (!qrDialog.open) return;
  const {ssid, password} = status?.config || {};
  const active = status?.active;
  $('#qrState').textContent = active ? '热点运行中' : '热点已关闭';
  $('#qrState').className = 'badge ' + (active ? 'badge-ok' : 'badge-soft');
  $('#qrSsid').textContent = ssid || '尚未设置名称';
  try {
    if (active && status.ssid && status.ssid !== ssid)
      throw Error('当前热点名称与保存的配置不同，请先核对网络配置。');
    const payload = wifiPayload(ssid, password);
    if (payload !== qrLast) {
      const Qr = window.qrcodegen?.QrCode;
      if (!Qr) throw Error('本地二维码组件未加载，请重启应用。');
      const code = Qr.encodeText(payload, Qr.Ecc.MEDIUM);
      const scale = Math.floor(1024 / (code.size + 8));
      const px = (code.size + 8) * scale;
      qrCanvas.width = qrCanvas.height = px;
      const ctx = qrCanvas.getContext('2d');
      ctx.fillStyle = '#fff';
      ctx.fillRect(0, 0, px, px);
      ctx.fillStyle = '#000';
      for (let y = 0; y < code.size; y++) {
        for (let x = 0; x < code.size; x++) {
          if (code.getModule(x,y)) ctx.fillRect((x + 4) * scale, (y + 4) * scale, scale, scale);
        }
      }
      qrLast = payload;
    }
    $('#qrHint').textContent = (active ? '用手机相机或 Wi-Fi 设置中的扫一扫连接。' : '开启热点后，其他设备即可扫码连接。') +
      '\n二维码包含热点密码，请仅向可信的人展示。';
  } catch (e) {
    qrLast = '';
    qrCanvas.width = 0;
    $('#qrHint').textContent = e.message;
  }
  $('#qrPreview').hidden = !qrLast;
  $('#qrSave').disabled = $('#qrZoom').disabled = !qrLast;
}

function zoomQr(large) {
  qrDialog.classList.toggle('large', large);
  $('#qrZoom').textContent = large ? '缩小' : '放大';
  $('#qrZoom').setAttribute('aria-pressed', String(large));
}
$('#qrOpen').onclick = () => {
  zoomQr(false);
  qrDialog.showModal();
  refreshQr();
};
$('#qrZoom').onclick = $('#qrPreview').onclick = () => zoomQr(!qrDialog.classList.contains('large'));
$('#qrClose').onclick = () => qrDialog.close();
qrDialog.onclose = () => {
  qrCanvas.width = 0;
  qrLast = '';
};
document.addEventListener('visibilitychange', () => {
  if (document.hidden && qrDialog.open) qrDialog.close();
});
$('#qrSave').onclick = () => {
  refreshQr();
  if (!qrLast) return;
  const link = document.createElement('a');
  link.download = 'kitewifi.png';
  link.href = qrCanvas.toDataURL('image/png');
  link.click();
};
$('#aboutOpen').onclick = () => $('#aboutDialog').showModal();
$('#aboutClose').onclick = () => $('#aboutDialog').close();

function render(s) {
  if (!s) return;
  status = s;
  refreshQr();
  const on = Boolean(s.active);

  el.statusDot.className = 'dot' + (busy ? ' pending' : on ? ' on' : '');
  el.statusText.textContent = busy ? '处理中…' : on ? '热点运行中' : '热点已关闭';
  el.ssidTitle.textContent = s.ssid || s.config?.ssid || '未设置';
  el.methodText.textContent = on
    ? (s.method === 'offline_ap'
        ? '离线热点 · Wi-Fi Direct 本地共享（未联网）'
        : `通过 ${s.method === 'winrt' ? '系统热点' : '承载网络'} 共享 · 上行 ${s.uplinkNic?.name || '—'}`)
    : '开启后，设备连接即可上网';

  el.powerBtn.setAttribute('aria-pressed', String(on));
  el.powerLabel.textContent = on ? '关闭热点' : '开启热点';
  el.adminBadge.hidden = Boolean(s.admin);
  document.body.classList.toggle('hotspot-on', on);

  el.kvSsid.textContent = s.config?.ssid || '—';
  renderPassword();
  el.kvBand.textContent = BAND_LABEL[s.config?.band] || '自动';
  el.kvUplink.textContent = s.uplinkNic?.name
    ? `${s.uplinkNic.name}${s.uplinkNic.ipv4?.[0] ? ' · ' + s.uplinkNic.ipv4[0] : ''}`
    : '—';

  el.rateDown.textContent = fmtRate(s.traffic?.inBps);
  el.rateUp.textContent = fmtRate(s.traffic?.outBps);

  renderDevices(s.clients || []);
  renderChart(s.traffic?.history);
  renderLogs(s.logs);

  const net = s.network || {};
  if (document.activeElement !== el.totalMbps) el.totalMbps.value = net.totalMbps || '';
  if (document.activeElement !== el.hostPrio) el.hostPrio.value = String(net.hostPrio || 3);
  const autoEst = net.autoMbps || Math.round((s.uplinkNic?.speedMbps || 0) * 0.9);
  el.policyHint.textContent = net.auto
    ? (autoEst > 0 ? `自动：按上行链路速率的 90%（当前约 ${autoEst} Mbps），填 0 保持自动` : '自动：按上行链路速率的 90%，填 0 保持自动')
    : `手动上限 ${net.totalMbps} Mbps`;

  el.tIpv6.checked = s.config?.stealth?.ipv6 ?? false;
  el.tMcast.checked = s.config?.stealth?.multicast ?? false;
  el.tTtl.checked = Boolean(s.config?.stealth?.ttl);
  if (el.tOfflineHotspot && !el.tOfflineHotspot.disabled) {
    el.tOfflineHotspot.checked = s.config?.offlineHotspot !== false;
  }
  const mir = $('#driverMirrorInput');
  if (mir && document.activeElement !== mir && s.config && typeof s.config.driverMirror === 'string') {
    mir.value = s.config.driverMirror;
  }

  const ttlState = s.stealth?.ttl || 'missing';
  paintDataPlane(Boolean(s.dataplane));
  const av = $('#appVer');
  if (av && s.appVersion) av.textContent = s.appVersion;
  if (el.topVer && s.appVersion && !el.topVer.classList.contains('has-update')) el.topVer.textContent = s.appVersion;
  if (el.permState) el.permState.textContent = s.admin ? '管理员' : '普通用户';
  if (el.ttlTag) {
    el.ttlTag.textContent = ttlState === 'active' ? '运行中' : ttlState === 'ready' ? '已就绪' : '未安装';
    el.ttlTag.className = 'badge ' + (ttlState === 'active' ? 'badge-ok' : ttlState === 'ready' ? 'badge-soft' : 'badge-warn');
  }

  if (el.dpBadge) {
    el.dpBadge.hidden = !on;
    if (ttlState === 'active') {
      el.dpBadge.textContent = '数据面 运行中';
      el.dpBadge.className = 'badge badge-ok';
    } else if (ttlState === 'ready') {
      el.dpBadge.textContent = '数据面 未运行';
      el.dpBadge.className = 'badge badge-warn';
    } else {
      el.dpBadge.textContent = '数据面 缺失';
      el.dpBadge.className = 'badge badge-warn';
    }
  }
}

// ---------------- events ----------------

async function toggleHotspot() {
  if (busy) return;
  const on = Boolean(status?.active);
  if (!status?.admin) {
    toast('需要管理员权限：请点击上方「授予管理员权限」按钮', true);
    return;
  }

  busy = true;
  el.powerBtn.disabled = true;
  el.statusText.textContent = on ? '正在关闭…' : '正在启动…';
  el.statusDot.className = 'dot pending';

  try {
    const body = on
      ? { action: 'stop' }
      : { action: 'start', ssid: status.config?.ssid, password: status.config?.password, band: status.config?.band };
    const r = await api('/api/hotspot', { method: 'POST', body: JSON.stringify(body) });
    if (!r.ok) toast(r.error || '操作失败', true);
    else toast(on ? '热点已关闭' : '热点已开启');
    for (const w of r.warnings || []) toast(w, true);
  } catch (e) {
    toast(e.message, true);
  } finally {
    busy = false;
    el.powerBtn.disabled = false;
  }
}

el.powerBtn.addEventListener('click', toggleHotspot);

el.themeBtn.addEventListener('click', () => {
  const next = document.documentElement.dataset.theme === 'light' ? 'dark' : 'light';
  document.documentElement.dataset.theme = next;
  try { localStorage.setItem('rw-theme', next); } catch {}
  if (status) renderChart(status.traffic?.history);
});

el.restartBtn.addEventListener('click', async () => {
  if (busy) return;
  if (!status?.admin) {
    toast('需要管理员权限：请点击上方「授予管理员权限」按钮', true);
    return;
  }
  busy = true;
  el.restartBtn.disabled = true;
  el.powerBtn.disabled = true;
  el.statusText.textContent = '正在重启…';
  el.statusDot.className = 'dot pending';
  try {
    const r = await api('/api/hotspot/restart', { method: 'POST', body: '{}' });
    if (!r.ok) toast(r.error || '重启失败', true);
    else toast('热点已重启');
    for (const w of r.warnings || []) toast(w, true);
  } catch (e) {
    toast(e.message, true);
  } finally {
    busy = false;
    el.restartBtn.disabled = false;
    el.powerBtn.disabled = false;
  }
});

async function saveStealth() {
  const r = await api('/api/stealth', {
    method: 'POST',
    body: JSON.stringify({ ipv6: el.tIpv6.checked, multicast: el.tMcast.checked, ttl: el.tTtl.checked }),
  });
  if (!r.ok) toast(r.error || '设置失败', true);
  else if (r.ttl && !r.ttl.ok) toast(`数据面启动失败：${r.ttl.error || '需要管理员权限'}`, true);
}

el.tIpv6.addEventListener('change', saveStealth);
el.tMcast.addEventListener('change', saveStealth);
el.tTtl.addEventListener('change', saveStealth);

// ---------------- autostart (Task Scheduler \KwifiAutoStart) ----------------

let lastAutostart = null;

function updateBehaviorText() {
  if (!el.asBehavior) return;
  const asOn = Boolean(el.tAutostart?.checked);
  const hsOn = Boolean(el.tAutoHotspot?.checked);
  if (!asOn) {
    el.asBehavior.textContent = '仅手动';
  } else if (hsOn) {
    el.asBehavior.textContent = '托盘 + 开热点';
  } else {
    el.asBehavior.textContent = '托盘常驻';
  }
}

function renderAutostart(data) {
  lastAutostart = data || {};
  const enabled = Boolean(data?.enabled);
  const method = data?.method || 'none';
  const pathMatch = Boolean(data?.pathMatch);
  const legacyFound = Boolean(data?.legacyFound);
  const accessDenied = Boolean(data?.accessDenied);

  if (el.tAutostart) el.tAutostart.checked = enabled;

  if (el.autostartBadge) {
    if (method === 'task' && pathMatch) {
      el.autostartBadge.textContent = '计划任务 · 免 UAC';
      el.autostartBadge.className = 'badge badge-ok';
    } else if (method === 'task') {
      el.autostartBadge.textContent = '路径已变更';
      el.autostartBadge.className = 'badge badge-warn';
    } else if (method === 'legacy_run' || method === 'legacy_startup') {
      el.autostartBadge.textContent = '旧版自启 · 需升级';
      el.autostartBadge.className = 'badge badge-warn';
    } else if (accessDenied) {
      el.autostartBadge.textContent = '需要提权查看';
      el.autostartBadge.className = 'badge badge-warn';
    } else {
      el.autostartBadge.textContent = '未启用';
      el.autostartBadge.className = 'badge badge-soft';
    }
  }

  if (el.asMethod) {
    if (method === 'task') el.asMethod.textContent = '计划任务';
    else if (method === 'legacy_run') el.asMethod.textContent = '旧注册表 Run';
    else if (method === 'legacy_startup') el.asMethod.textContent = '旧启动文件夹';
    else el.asMethod.textContent = '未启用';
  }

  if (el.asPrompts) {
    if (method === 'task' && pathMatch) el.asPrompts.textContent = '0 次';
    else if (method === 'legacy_run' || method === 'legacy_startup') el.asPrompts.textContent = '每次弹窗';
    else if (method === 'task') el.asPrompts.textContent = '待更新路径';
    else el.asPrompts.textContent = '—';
  }

  if (el.autostartActionBox) {
    if (method === 'legacy_run' || method === 'legacy_startup') {
      el.autostartActionBox.hidden = false;
      el.autostartActionMsg.textContent = '检测到旧版自启项，开机仍会弹窗确认，建议一键升级为免确认计划任务。';
      el.autostartActionBtn.textContent = '升级为免确认自启';
    } else if (method === 'task' && !pathMatch) {
      el.autostartActionBox.hidden = false;
      el.autostartActionMsg.textContent = '当前程序位置与计划任务记录不一致，点击更新可避免启动旧文件。';
      el.autostartActionBtn.textContent = '更新自启程序路径';
    } else if (method === 'task' && legacyFound) {
      el.autostartActionBox.hidden = false;
      el.autostartActionMsg.textContent = '检测到残留的旧版自启/服务项，点击清理避免重复启动。';
      el.autostartActionBtn.textContent = '清理残留项';
    } else {
      el.autostartActionBox.hidden = true;
    }
  }

  if (el.autostartHint) {
    el.autostartHint.title = data?.command || '';
    if (method === 'task' && pathMatch) {
      el.autostartHint.textContent = '已启用计划任务 \\KwifiAutoStart，开机静默以管理员驻留托盘（0 次确认）。';
    } else if (method === 'legacy_run' || method === 'legacy_startup') {
      el.autostartHint.textContent = '当前仍使用旧版自启，点击上方「升级为免确认自启」即可消除开机弹窗。';
    } else if (accessDenied) {
      el.autostartHint.textContent = '当前为普通用户权限，无法读取系统计划任务详情；开启或点击上方「授予管理员权限」后可查看和修改。';
    } else {
      el.autostartHint.textContent = '开启自启只需授权一次；此后每次开机均直接静默启动，不再弹出任何确认框。';
    }
  }

  updateBehaviorText();
}

async function loadAutostart() {
  try {
    const r = await api('/api/autostart');
    if (!r.ok) return;
    renderAutostart(r.data);
  } catch {}
}

async function applyAutostart(want, btn) {
  if (el.tAutostart) el.tAutostart.disabled = true;
  if (btn) btn.disabled = true;
  try {
    const r = await api('/api/autostart', {
      method: 'POST',
      body: JSON.stringify({ enabled: want }),
    });
    if (!r.ok) {
      if (el.tAutostart && lastAutostart) el.tAutostart.checked = Boolean(lastAutostart.enabled);
      toast(r.error || '设置失败', true);
    } else {
      renderAutostart(r.data);
      toast(want ? '已开启免确认开机自启（开机直接静默运行）' : '已关闭开机自启并清理残留项');
    }
  } catch (e) {
    if (el.tAutostart && lastAutostart) el.tAutostart.checked = Boolean(lastAutostart.enabled);
    toast(e.message, true);
  } finally {
    if (el.tAutostart) el.tAutostart.disabled = false;
    if (btn) btn.disabled = false;
  }
}

el.tAutostart?.addEventListener('change', () => applyAutostart(el.tAutostart.checked, null));
el.autostartActionBtn?.addEventListener('click', () => applyAutostart(true, el.autostartActionBtn));

loadAutostart();

// ---------------- auto hotspot at boot ----------------

async function loadAutoHotspot() {
  try {
    const r = await api('/api/config');
    if (r.ok && r.data) {
      el.tAutoHotspot.checked = Boolean(r.data.autoHotspot);
      if (el.tOfflineHotspot) el.tOfflineHotspot.checked = r.data.offlineHotspot !== false;
      updateBehaviorText();
    }
  } catch {}
}

el.tOfflineHotspot?.addEventListener('change', async () => {
  const want = el.tOfflineHotspot.checked;
  el.tOfflineHotspot.disabled = true;
  try {
    const r = await api('/api/config', {
      method: 'POST',
      body: JSON.stringify({ offlineHotspot: want }),
    });
    if (!r.ok) {
      el.tOfflineHotspot.checked = !want;
      toast(r.error || '设置失败', true);
    } else {
      toast(want ? '已开启：未联网也能开启热点' : '已关闭：仅在联网时允许开启热点');
    }
  } catch (e) {
    el.tOfflineHotspot.checked = !want;
    toast(e.message, true);
  } finally {
    el.tOfflineHotspot.disabled = false;
  }
});

el.tAutoHotspot.addEventListener('change', async () => {
  const want = el.tAutoHotspot.checked;
  el.tAutoHotspot.disabled = true;
  try {
    const r = await api('/api/config', {
      method: 'POST',
      body: JSON.stringify({ autoHotspot: want }),
    });
    if (!r.ok) {
      el.tAutoHotspot.checked = !want;
      toast(r.error || '设置失败', true);
    } else {
      updateBehaviorText();
      if (want && !el.tAutostart?.checked) {
        toast('已开启自动开热点；请同时开启上方「开机自启（免确认）」以便开机生效');
      } else {
        toast(want ? '已开启：开机启动后自动开热点' : '已关闭自动开热点');
      }
    }
  } catch (e) {
    el.tAutoHotspot.checked = !want;
    toast(e.message, true);
  } finally {
    el.tAutoHotspot.disabled = false;
  }
});

loadAutoHotspot();

// ---------------- administrator rights on demand ----------------

async function refreshAdmin() {
  try {
    const r = await api('/api/elevate');
    if (!r.ok) return;
    const admin = Boolean(r.data?.admin);
    if (el.adminBanner) el.adminBanner.hidden = admin;
    if (el.permState) el.permState.textContent = admin ? '管理员' : '普通用户';
    document.body.classList.toggle('is-admin', admin);
  } catch {}
}

el.elevateBtn?.addEventListener('click', async () => {
  el.elevateBtn.disabled = true;
  el.elevateBtn.textContent = '正在请求…';
  try {
    const r = await api('/api/elevate', { method: 'POST' });
    if (r.data?.handover) {
      toast('已请求管理员权限，程序会重新启动');
      el.adminBanner.hidden = true;
    } else if (r.data?.admin) {
      el.adminBanner.hidden = true;
    }
  } catch {
    el.elevateBtn.disabled = false;
    el.elevateBtn.textContent = '授予管理员权限';
  }
});

refreshAdmin();

el.doctorCopy?.addEventListener('click', async () => {
  try {
    await navigator.clipboard.writeText($('#doctorOut').textContent || '');
    toast('诊断内容已复制');
  } catch {
    toast('复制失败，请手动选中', true);
  }
});

function paintDataPlane(up) {
  const dp = $('#dpState');
  if (!dp) return;
  dp.textContent = up ? '运行中' : '未运行';
  dp.classList.toggle('warn-text', !up);
}

const listenAddr = $('#listenAddr');
if (listenAddr) listenAddr.textContent = `127.0.0.1:${location.port || 17899}`;

async function saveNetwork() {
  const r = await api('/api/network', {
    method: 'POST',
    body: JSON.stringify({
      totalMbps: Math.max(0, Number(el.totalMbps.value) || 0),
      hostPrio: Number(el.hostPrio.value),
    }),
  });
  if (!r.ok) toast(r.error || '保存失败', true);
  else toast('带宽策略已更新');
}

el.totalMbps.addEventListener('change', saveNetwork);
el.hostPrio.addEventListener('change', saveNetwork);

$('#editNetBtn').addEventListener('click', () => {
  $('#fSsid').value = status?.config?.ssid || '';
  $('#fPass').value = status?.config?.password || '';
  $('#fBand').value = status?.config?.band || 'auto';
  el.netDialog.showModal();
});

$('#netForm').addEventListener('submit', async (e) => {
  if (e.submitter?.value !== 'save') return;
  e.preventDefault();
  const ssid = $('#fSsid').value.trim();
  const password = $('#fPass').value;
  const band = $('#fBand').value;
  await api('/api/config', { method: 'POST', body: JSON.stringify({ ssid, password, band }) });
  el.netDialog.close();
  if (status?.active) {
    await api('/api/hotspot', { method: 'POST', body: JSON.stringify({ action: 'stop' }) });
    const r = await api('/api/hotspot', { method: 'POST', body: JSON.stringify({ action: 'start', ssid, password, band }) });
    if (!r.ok) toast(r.error, true);
    else toast('已按新配置重启热点');
  } else {
    toast('已保存');
  }
});

$('#doctorBtn').addEventListener('click', () => {
  switchView('diagnose');
  if (!lastDiagnose) runDiagnose();
});

$('#rawDoctorBtn')?.addEventListener('click', async () => {
  el.doctorOut.textContent = '正在诊断…';
  el.doctorDialog.showModal();
  const r = await api('/api/doctor');
  el.doctorOut.textContent = JSON.stringify(r.data || r, null, 2);
});

$('#quitBtn').addEventListener('click', async () => {
  await api('/api/quit', { method: 'POST', body: JSON.stringify({ stopHotspot: status?.active }) });
  toast('已退出，可关闭此窗口');
  setTimeout(() => window.close(), 600);
});

// ---------------- multi-view navigation ----------------

let currentView = 'hotspot';
let nicsData = [];
let selectedNic = null;
let lastDrivers = [];
let pendingInstallDriver = null;
let lastDiagnose = null;
let nicsLoaded = false;

const viewMap = {
  hotspot: $('#viewHotspot'),
  apps: $('#viewApps'),
  files: $('#viewFiles'),
  campus: $('#viewCampus'),
  drivers: $('#viewDrivers'),
  diagnose: $('#viewDiagnose'),
};

function switchView(name) {
  currentView = name;
  if (name === 'apps') refreshApps();
  if (name === 'files') fileCommand('status');
  for (const [k, pane] of Object.entries(viewMap)) {
    if (pane) pane.hidden = k !== name;
  }
  document.querySelectorAll('.top-nav-btn').forEach((btn) => {
    const active = btn.dataset.view === name;
    btn.classList.toggle('active', active);
    btn.setAttribute('aria-selected', String(active));
  });
  if (name === 'campus') campusSend('refresh');
  if (name === 'drivers' && !nicsLoaded) {
    loadNics();
  }
  if (name === 'diagnose' && !lastDiagnose) {
    runDiagnose();
  }
}

document.querySelectorAll('.top-nav-btn').forEach((btn) => {
  btn.addEventListener('click', () => switchView(btn.dataset.view));
});

function escHtml(s) {
  return String(s ?? '')
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

// ---------------- NIC detection & Driver manager ----------------

function updateSelectedNicSummary() {
  const sum = $('#selectedNicSummary');
  const link = $('#vendorSupportLink');
  if (!selectedNic) {
    if (sum) sum.textContent = '请先在上方选择一张物理网卡，检索最新与历史驱动版本';
    return;
  }
  if (sum) {
    sum.textContent = `${selectedNic.name} (${selectedNic.description}) · 当前驱动 v${selectedNic.driverVersion || '未知'} · HWID ${selectedNic.primaryHwid || '未知'}`;
  }
  if (link && selectedNic.vendorSupportUrl) {
    link.href = selectedNic.vendorSupportUrl;
    link.textContent = `${selectedNic.vendorName || '厂商'}官网驱动页`;
  }
}

let driverBusy = false;
let driverBackups = [];
let driverHistory = [];
let searchGeneration = 0;
function clearCandidates() {
  searchGeneration++;
  lastDrivers = [];
  $('#driverList').replaceChildren();
  $('#driversEmpty').hidden = false;
  $('#driversEmpty p').textContent = '尚未检索驱动版本';
}
function renderNics(data) {
  const grid = $('#nicGrid');
  const empty = $('#nicsEmpty');
  const osMeta = $('#osMetaText');
  if (!grid) return;

  nicsData = Array.isArray(data?.nics) ? data.nics : [];
  if (osMeta && data?.osInfo) {
    osMeta.textContent = `当前系统：${data.osInfo.osLabel || ''} (Build ${data.osInfo.build || ''}) · 检测到 ${nicsData.length} 个网络适配器`;
  }
  if (!nicsData.length) {
    selectedNic = null;
    clearCandidates();
    grid.innerHTML = '';
    if (empty) {
      empty.hidden = false;
      empty.querySelector('p').textContent = '未检测到网络适配器';
    }
    return;
  }
  if (empty) empty.hidden = true;

  selectedNic = nicsData.find(n => n.pnpDeviceId === selectedNic?.pnpDeviceId && n.name === selectedNic?.name);
  if (!selectedNic) {
    selectedNic = nicsData.find((n) => n.isPhysical && n.status === 'Up')
      || nicsData.find((n) => n.isPhysical)
      || nicsData[0];
  }
  updateSelectedNicSummary();
  clearCandidates();
  renderBackups();
  grid.innerHTML = nicsData.map((n, idx) => {
    const isSel = selectedNic && selectedNic.pnpDeviceId === n.pnpDeviceId && selectedNic.name === n.name;
    const isUp = n.status === 'Up';
    const mediaTag = n.mediaType === 'wifi' ? 'Wi-Fi' : n.mediaType === 'ethernet' ? '有线以太网' : '虚拟/其他';
    const ipv4 = (n.ipv4 && n.ipv4.length) ? n.ipv4[0] : '—';
    const speed = n.speedMbps > 0 ? `${n.speedMbps} Mbps` : (n.linkSpeed || '—');
    const errHtml = n.errorCode ? `<span class="badge badge-warn">异常代码 ${escHtml(n.errorCode)}</span>` : '';
    const phyTag = n.isPhysical ? '<span class="badge badge-soft">物理网卡</span>' : '<span class="badge badge-soft">虚拟适配器</span>';
    return `
      <div class="nic-card ${isSel ? 'selected' : ''}" data-nic-idx="${idx}">
        <div class="nic-top">
          <div>
            <div class="nic-title">${escHtml(n.name)} <span class="badge ${isUp ? 'badge-ok' : 'badge-soft'}">${isUp ? '已连接' : escHtml(n.status)}</span> ${phyTag} ${errHtml}</div>
            <div class="nic-sub">${escHtml(n.description)} · ${mediaTag}</div>
          </div>
        </div>
        <div class="nic-facts mono-text">
          <div><span class="nic-fact-k">驱动版本</span>${escHtml(n.driverVersion || '—')}</div>
          <div><span class="nic-fact-k">发布日期</span>${escHtml(n.driverDate || '—')}</div>
          <div><span class="nic-fact-k">提供方</span>${escHtml(n.driverProvider || n.vendorName || '—')}</div>
          <div><span class="nic-fact-k">INF</span>${escHtml(n.infName || '—')}</div>
          <div><span class="nic-fact-k">IPv4</span>${escHtml(ipv4)}</div>
          <div><span class="nic-fact-k">速率</span>${escHtml(speed)}</div>
          <div style="grid-column:1/-1"><span class="nic-fact-k">HWID</span>${escHtml(n.primaryHwid || n.pnpDeviceId || '—')}</div>
          ${n.wifiStandards ? `<div style="grid-column:1/-1"><span class="nic-fact-k">无线协议</span>${escHtml(n.wifiStandards)}</div>` : ''}
        </div>
      </div>`;
  }).join('');

  grid.querySelectorAll('.nic-card').forEach((card) => {
    card.addEventListener('click', () => {
      const i = Number(card.dataset.nicIdx);
      if (!Number.isNaN(i) && nicsData[i]) {
        selectedNic = nicsData[i];
        renderNics({ osInfo: data?.osInfo, nics: nicsData });
      }
    });
  });
}

async function loadNics() {
  const btn = $('#refreshNicsBtn');
  if (btn) btn.disabled = true;
  if (!nicsData.length && $('#nicsEmpty')) $('#nicsEmpty').hidden = false;
  try {
    const r = await api('/api/nics');
    if (!r.ok) {
      toast(r.error || '网卡检测失败', true);
    } else {
      nicsLoaded = true;
      renderNics(r.data);
      await loadDriverBackups();
    }
  } catch (e) {
    toast(e.message, true);
  } finally {
    if (btn) btn.disabled = false;
  }
}

$('#refreshNicsBtn')?.addEventListener('click', loadNics);

async function saveDriverMirror() {
  const inp = $('#driverMirrorInput');
  if (!inp) return;
  const val = inp.value.trim();
  if (val && !/^https:\/\//i.test(val)) return toast('镜像源需要 HTTPS 地址',true);
  const r = await api('/api/config', {
    method: 'POST',
    body: JSON.stringify({ driverMirror: val }),
  });
  if (!r.ok) toast(r.error || '保存镜像源失败', true);
  else toast(val ? '自定义镜像源已保存' : '已清除自定义镜像源');
}

$('#saveMirrorBtn')?.addEventListener('click', saveDriverMirror);

function setDriverProgress(show, text = '') {
  const box = $('#driverProgress');
  const lbl = $('#driverProgressText');
  if (box) box.hidden = !show;
  if (lbl && text) lbl.textContent = text;
}

function renderDrivers(data) {
  const listEl = $('#driverList');
  const empty = $('#driversEmpty');
  if (!listEl) return;

  lastDrivers = Array.isArray(data?.drivers) ? data.drivers : [];
  if (!lastDrivers.length) {
    listEl.innerHTML = '';
    if (empty) {
      empty.hidden = false;
      empty.querySelector('p').textContent = '未检索到匹配驱动';
    }
    return;
  }
  if (empty) empty.hidden = true;

  listEl.innerHTML = lastDrivers.map((d, idx) => {
    const badges = [];
    if (d.isLatest) badges.push('<span class="badge badge-soft">最高版本</span>');
    if (driverHistory.some(h => h.device === selectedNic?.pnpDeviceId && h.targetVersion === d.version && ['failed','offline','restored'].includes(h.status)))
      badges.push('<span class="badge badge-warn">曾出现异常</span>');
    if (d.isCurrent) badges.push('<span class="badge badge-ok">当前已装</span>');
    else if (d.relation === 'newer') badges.push('<span class="badge badge-soft">较新版本</span>');
    else if (d.relation === 'older') badges.push('<span class="badge badge-warn">历史版本</span>');
    badges.push(`<span class="badge badge-soft">${d.sourceType === 'mirror' ? '镜像源' : '微软官方'}</span>`);

    const btnText = '下载并检查';
    const btnCls = 'ghost-btn small';
    return `
      <div class="driver-row ${d.isCurrent ? 'is-current' : ''}">
        <div class="driver-row-main">
          <div class="driver-row-head">
            <span class="driver-ver mono-num">v${escHtml(d.version)}</span>
            ${badges.join('')}
          </div>
          <div class="driver-row-sub">${escHtml(d.title)}</div>
          <div class="driver-row-sub mono-text">发布日期：${escHtml(d.date || '—')} · 大小：${escHtml(d.size || '—')} · 适用：${escHtml(d.products || 'Windows 10/11')}</div>
        </div>
        <div class="driver-row-actions">
          <button class="${btnCls}" type="button" data-drv-idx="${idx}">${btnText}</button>
        </div>
      </div>`;
  }).join('');

  listEl.querySelectorAll('[data-drv-idx]').forEach((btn) => {
    btn.addEventListener('click', () => {
      const i = Number(btn.dataset.drvIdx);
      if (lastDrivers[i]) openDriverConfirm(lastDrivers[i]);
    });
  });
}

async function searchDrivers() {
  if (!selectedNic) {
    await loadNics();
  }
  if (!selectedNic) {
    toast('未找到可用网卡', true);
    return;
  }
  if (driverBusy) return;
  if (!selectedNic.isPhysical) return toast('请选择物理网卡', true);
  const generation = ++searchGeneration;
  const btn = $('#searchDriversBtn');
  if (btn) btn.disabled = true;
  setDriverProgress(true, `正在从官方与镜像源检索 ${selectedNic.primaryHwid || selectedNic.description} 的最新与历史驱动…`);
  try {
    const mirrorUrl = ($('#driverMirrorInput')?.value || '').trim();
    const source = $('#driverSource')?.value || 'both';
    const customVersion = ($('#driverVerFilter')?.value || '').trim();
    const r = await api('/api/drivers/search', {
      method: 'POST',
      body: JSON.stringify({
        hwid: selectedNic.primaryHwid || '',
        query: selectedNic.description || selectedNic.name || '',
        currentVersion: selectedNic.driverVersion || '',
        source,
        mirrorUrl,
        customVersion,
      }),
    });
    if (generation !== searchGeneration) return;
    if (!r.ok) {
      toast(r.error || '驱动检索失败', true);
    } else {
      renderDrivers(r.data);
      toast(`已获取 ${r.data?.total || 0} 个可用驱动版本`);
      for (const w of r.warnings || []) toast(w, true);
    }
  } catch (e) {
    toast(e.message, true);
  } finally {
    setDriverProgress(false);
    if (btn) btn.disabled = false;
  }
}

$('#searchDriversBtn')?.addEventListener('click', searchDrivers);

function reportDriver(text, tone = 'warn') {
  const box = $('#driverResult');
  box.textContent = text;
  box.dataset.tone = tone;
  box.hidden = false;
}

function targetFor(nic) {
  return { pnpDeviceId: nic.pnpDeviceId, currentVersion: nic.driverVersion, infName: nic.infName };
}

const changeLabels = {
  online: '版本已核实，公网可用', offline: '版本已核实，公网未恢复', reboot: '待重启后复检',
  restored: '已自动还原原驱动', rollback_reboot: '回滚待重启', failed: '操作失败',
  applying: '正在执行或上次中断，需复检',
};

async function openDriverConfirm(drv) {
  if (driverBusy) return;
  if (!status?.admin) return toast('请先授予管理员权限，再检查驱动', true);
  const nic = selectedNic;
  if (!nic?.isPhysical || !nic.pnpDeviceId) return toast('请选择物理网卡', true);
  const generation = searchGeneration;
  driverBusy = true;
  $('#driverResult').hidden = true;
  setDriverProgress(true, '正在下载并检查硬件 ID、系统兼容性和驱动签名，尚未安装…');
  try {
    const r = await api('/api/drivers/prepare', {method:'POST', body:JSON.stringify({
      ...targetFor(nic), version:drv.version, updateId:drv.updateId, sourceType:drv.sourceType,
      mirrorUrl:$('#driverMirrorInput').value.trim(), directUrl:drv.directUrl,
    })});
    if (generation !== searchGeneration) return reportDriver('网卡或列表已变化，请重新检查。');
    if (!r.ok || !r.data?.ticket) return reportDriver(r.error || '驱动未通过预检', 'fail');
    const check = r.data;
    pendingInstallDriver = { ...targetFor(nic), ticket:check.ticket, version:drv.version };
    $('#dcTitle').textContent = drv.relation === 'older' ? '确认降级驱动' : '确认切换驱动';
    $('#dcDesc').textContent = nic.name + ' · ' + nic.description;
    $('#dcCurVer').textContent = nic.driverVersion;
    $('#dcTargetVer').textContent = drv.version;
    $('#dcSource').textContent = drv.sourceType === 'mirror' ? '镜像源' : '微软更新目录';
    $('#dcSize').textContent = (check.size / 1048576).toFixed(1) + ' MB';
    $('#dcMatch').dataset.tone = 'ok';
    const prior = driverHistory.some(h => h.device === nic.pnpDeviceId && h.targetVersion === drv.version && ['failed','offline','restored'].includes(h.status));
    $('#dcMatch').textContent = (check.recommended && !prior ? '推荐版本 · ' : '') + '签名有效 · ' + check.inf + ' · ' + check.provider + '\n' + check.hardware;
    $('#dcWarning').textContent = (prior ? '此版本曾出现异常。' : '') +
      (check.up ? '该网卡正在使用，切换将中断连接。' : '该网卡当前未连接。') +
      (status?.active ? '热点可能断开，联网后尝试恢复。' : '') + '请先保存工作，期间不要退出程序。';
    $('#driverConfirmDialog').showModal();
  } catch (e) { reportDriver(e.message,'fail'); }
  finally { driverBusy = false; setDriverProgress(false); }
}

async function changeDriver(request, rollback) {
  if (driverBusy) return;
  if (!status?.admin) return toast('需要管理员权限',true);
  if (request.pnpDeviceId !== selectedNic?.pnpDeviceId) return toast('目标已变化，请重新选择',true);
  driverBusy = true;
  $('#driverResult').hidden = true;
  setDriverProgress(true, '正在核验备份、切换驱动并等待联网恢复，请勿关闭程序…');
  try {
    const r = await api('/api/drivers/' + (rollback ? 'rollback' : 'install'), {
      method:'POST', body:JSON.stringify({...request, confirmed:true, restoreHotspot:!!status.active}),
    });
    const data = r.data;
    const message = r.ok ? changeLabels[data?.status] : r.error;
    const details = [message || '无法确认操作结果，请复检', data?.installedVersion && '实际版本 ' + data.installedVersion,
      verdicts[data?.network]?.[0], ...(r.warnings || [])].filter(Boolean);
    reportDriver(details.join(' · '), !r.ok ? 'fail' : data?.status === 'online' ? 'ok' : 'warn');
    toast(details[0], !r.ok);
    lastDiagnose = null;
    clearCandidates();
    await loadNics();
  } catch (e) { reportDriver('未收到完整结果，请查看变更记录，勿重复安装。' + e.message,'fail'); }
  finally { setDriverProgress(false); driverBusy = false; }
}

$('#driverConfirmForm').addEventListener('submit', event => {
  if (event.submitter?.value !== 'save') return;
  event.preventDefault();
  const req = pendingInstallDriver;
  pendingInstallDriver = null;
  $('#driverConfirmDialog').close();
  if (req) changeDriver({...req, autoRollback:$('#dcRollback').checked, timeout:Number($('#dcTimeout').value)},false);
});

function renderBackups() {
  const id = selectedNic?.pnpDeviceId;
  const backups = driverBackups.filter(b => id && b.pnpDeviceId === id);
  $('#backupsEmpty').hidden = backups.length > 0;
  const el = $('#backupList');
  el.replaceChildren();
  for (const b of backups) {
    const row = document.createElement('div');
    row.className = 'driver-row';
    const label = document.createElement('div');
    label.className = 'driver-row-main';
    label.textContent = b.nicName + ' · v' + b.driverVersion + ' · ' + b.createdAt;
    const actions = document.createElement('div');
    actions.className = 'driver-row-actions';
    const add = (text,fn) => {
      const button = document.createElement('button');
      button.className = 'ghost-btn small';
      button.textContent = text;
      button.onclick = fn;
      actions.append(button);
    };
    if (b.hasNetwork) add('恢复网络设置', () => runDiagnoseFix('restore_network', null, selectedNic, b.id));
    add('回滚驱动', () => {
      if (!confirm('确认将 ' + selectedNic.description + ' 回滚到 ' + b.driverVersion + '？会先备份当前版本，网络将短暂中断。')) return;
      changeDriver({...targetFor(selectedNic),backupId:b.id,timeout:90},true);
    });
    row.append(label,actions);
    el.append(row);
  }
  const recent = driverHistory.filter(h => id && h.device === id);
  $('#changeHistory').replaceChildren(...recent.map(h => {
    const item = document.createElement('div');
    item.className = 'driver-row';
    item.textContent = [h.when, h.oldVersion + ' → ' + h.targetVersion, changeLabels[h.status], h.error, verdicts[h.network]?.[0]].filter(Boolean).join(' · ');
    return item;
  }));
  if (!recent.length) $('#changeHistory').textContent = '这张网卡还没有变更记录';
}

async function loadDriverBackups() {
  try {
    const r = await api('/api/drivers/backups');
    if (!r.ok) throw new Error(r.error || '备份读取失败');
    driverBackups = r.data?.backups || [];
    driverHistory = r.data?.history || [];
    renderBackups();
  } catch (e) { reportDriver(e.message,'fail'); }
}
$('#refreshBackupsBtn').onclick = loadDriverBackups;

// ---------------- Network Diagnostics & Repair ----------------

const verdicts = {
  missing: ['未检测到物理网卡','检查设备管理器中是否存在该设备。'],
  device: ['网卡设备异常','优先核对设备错误代码与近期驱动变更，必要时从本机备份回滚。'],
  link: ['网卡尚未连接','检查 Wi-Fi 开关、接入点或网线。'],
  dhcp: ['DHCP 未获得有效地址','先续租这张网卡的地址。若仍失败，检查路由器或重新连接原 Wi-Fi。'],
  duplicate: ['IP 地址冲突','检查路由器和静态地址分配。'],
  address: ['没有可用的 IPv4 地址','核对手动设置的 IP 地址和子网前缀。'],
  route: ['缺少 IPv4 默认网关','核对地址来源与路由设置。'],
  dns: ['域名解析失败','公网 TCP 可达，请检查 DNS 服务器与解析缓存。'],
  portal: ['可能需要校园网认证','打开校园网检查登录状态。认证前无需回滚驱动。'],
  unverified: ['暂未验证公网连接','检查上游、代理与 VPN。探测站点被屏蔽也会产生此结果。'],
  online: ['公网连接正常','所选网卡通过 HTTPS 响应校验。历史事件单独列出。'],
};
const DIAG_META = {
  hardware:'网卡硬件', driver:'驱动与签名', link:'连接与信号', dhcp:'DHCP 租约', address:'IP 地址',
  gateway:'网关与路由', dns:'DNS 解析', internet:'公网可用性', portal:'认证门户',
  proxy:'代理与 VPN', hotspot_stack:'热点与共享服务', events:'近期系统事件',
};
const repairNames = {campus:'校园网认证', renew_dhcp:'续租地址', flush_dns:'刷新 DNS', restart_nic:'重启网卡',
  reconnect_wifi:'重连 Wi-Fi', disable_proxy:'关闭系统代理', restart_hotspot_svc:'重启无线与共享服务',
  reset_winsock:'重置全局 Winsock，可能影响代理或 VPN，需要重启',restore_network:'恢复备份中的 IPv4 和 DNS 配置'};
function statusLabel(st) {
  return ({ok:'正常', warn:'注意', fail:'异常', skip:'跳过', info:'记录'})[st] || '未知';
}

function renderDiagnose(d) {
  lastDiagnose = d;
  const [headline,advice] = verdicts[d.verdict] || verdicts.unverified;
  $('#diagScoreCircle').textContent = String(d.score ?? '—');
  $('#diagScoreCircle').className = 'score-pill ' + d.level;
  $('#diagHeadline').textContent = headline;
  $('#diagSubline').textContent = (d.name || '自动选择') + ' · ' + d.timestamp + ' · IPv4';
  const hint = $('#diagAdvice');
  hint.hidden = false;
  hint.dataset.tone = d.level;
  hint.textContent = [advice,...(d.warnings || [])].join('\n');
  const grid = $('#diagGrid');
  grid.replaceChildren();
  for (const c of d.checks || []) {
    const card = document.createElement('div');
    card.className = 'diag-card is-' + c.status;
    const tone = c.status === 'ok' ? 'badge-ok' : ['warn','fail'].includes(c.status) ? 'badge-warn' : '';
    card.innerHTML = '<div class="diag-card-head"><div class="diag-card-title">' +
      escHtml(DIAG_META[c.id] || c.id) + '<span class="badge ' + tone + '">' + statusLabel(c.status) +
      '</span></div><span class="badge badge-mono">' + escHtml(c.metric || '—') +
      '</span></div><ul class="diag-details mono-text">' +
      (c.details || []).map(line => '<li>' + escHtml(line) + '</li>').join('') + '</ul>';
    if (c.fix && repairNames[c.fix]) {
      const fix = document.createElement('button');
      fix.textContent = repairNames[c.fix];
      fix.className = 'ghost-btn small';
      fix.onclick = () => runDiagnoseFix(c.fix,fix);
      card.append(fix);
    }
    grid.append(card);
  }
  document.querySelectorAll('[data-fix]').forEach(btn => {
    btn.disabled = (!d.pnpDeviceId && !['campus','backup'].includes(btn.dataset.fix)) ||
      (btn.dataset.fix === 'reconnect_wifi' && !d.wifi) || (btn.dataset.fix === 'renew_dhcp' && !d.dhcp);
  });
  // Keep a bounded history of summaries, without device IDs, addresses or credentials.
  try {
    const list = JSON.parse(localStorage.getItem('kwifi-diag-history') || '[]');
    list.unshift(d.timestamp + ' · ' + (d.name || '—') + ' · ' + headline);
    const recent = list.slice(0,20);
    localStorage.setItem('kwifi-diag-history',JSON.stringify(recent));
    $('#diagHistory').replaceChildren(...recent.map(line => {
      const row = document.createElement('div');
      row.className = 'driver-row';
      row.textContent = line;
      return row;
    }));
  } catch { $('#diagHistory').textContent = '本地历史记录不可用'; }
}

let diagnosticBusy = false;
async function runDiagnose() {
  if (diagnosticBusy) return;
  diagnosticBusy = true;
  const btn = $('#runDiagBtn');
  const selector = $('#diagTarget');
  const id = selector.value;
  btn.disabled = selector.disabled = true;
  btn.textContent = '正在检测…';
  lastDiagnose = null;
  $('#diagHeadline').textContent = '正在分层检测网络';
  $('#diagAdvice').hidden = true;
  $('#diagGrid').replaceChildren();
  $('#diagScoreCircle').textContent = '…';
  document.querySelectorAll('[data-fix]').forEach(b => { b.disabled = true; });
  try {
    const r = await api('/api/diagnose',{method:'POST',body:JSON.stringify({pnpDeviceId:id})});
    if (!r.ok || !r.data) throw new Error(r.error || '未获得有效诊断结果');
    selector.replaceChildren(new Option('自动选择上行网卡',''));
    for (const n of r.data.targets || []) selector.add(new Option(n.name + ' · ' + n.description,n.id));
    selector.value = id;
    renderDiagnose({...r.data,warnings:r.warnings});
  } catch (e) {
    $('#diagHeadline').textContent = '诊断未完成';
    $('#diagSubline').textContent = e.message;
    selector.value = '';
    toast(e.message,true);
  } finally {
    diagnosticBusy = false;
    btn.disabled = selector.disabled = false;
    btn.textContent = '重新诊断';
  }
}
$('#diagTarget').onchange = runDiagnose;
$('#runDiagBtn').onclick = runDiagnose;

async function runDiagnoseFix(fixAction, btn, target=lastDiagnose, backupId='') {
  if (fixAction === 'campus') return switchView('campus');
  if (fixAction === 'backup') {
    selectedNic = nicsData.find(n => n.pnpDeviceId === target?.pnpDeviceId) || target;
    switchView('drivers');
    if (nicsLoaded) await loadNics();
    return;
  }
  if (!target?.pnpDeviceId || !repairNames[fixAction]) return toast('请先诊断并选择物理网卡',true);
  if (driverBusy || diagnosticBusy) return toast('请等待当前操作完成',true);
  const scope = ['reconnect_wifi','renew_dhcp','restart_nic','restore_network'].includes(fixAction)
    ? '网卡「' + target.name + '」' : '系统范围';
  if (!confirm(scope + ' · ' + repairNames[fixAction] + '？\n可能中断连接或改变网络设置，执行后会重新检测。')) return;
  if (btn) btn.disabled = true;
  driverBusy = true;
  const out = $('#diagFixOut');
  let check = false;
  try {
    const r = await api('/api/diagnose/fix',{method:'POST',body:JSON.stringify({
      fixAction,pnpDeviceId:target.pnpDeviceId,backupId,confirmed:true,
    })});
    if (!r.ok) throw new Error(r.error || '操作未完成');
    out.textContent = r.data.output;
    out.hidden = false;
    check = !r.data.needsReboot;
    toast(check ? '命令已执行，等待网络复检' : '请重启系统后复检');
  } catch (e) {
    out.textContent = e.message; out.hidden = false;
    toast(e.message,true);
  } finally {
    driverBusy = false;
    if (btn) btn.disabled = false;
  }
  if (check) {
    const picker = $('#diagTarget');
    if (![...picker.options].some(o => o.value === target.pnpDeviceId)) picker.add(new Option(target.name,target.pnpDeviceId));
    picker.value = target.pnpDeviceId;
    await new Promise(resolve => setTimeout(resolve,2000));
    if (currentView !== 'diagnose') {
      lastDiagnose = null;
      switchView('diagnose');
    } else if (picker.value === target.pnpDeviceId) await runDiagnose();
  }
}

document.querySelectorAll('[data-fix]').forEach((btn) => {
  btn.addEventListener('click', () => runDiagnoseFix(btn.dataset.fix, btn));
});

$('#copyDiagBtn')?.addEventListener('click', async () => {
  if (!lastDiagnose) {
    toast('请先运行一次网络诊断', true);
    return;
  }
  try {
    const {targets, pnpDeviceId, ...report} = lastDiagnose;
    await navigator.clipboard.writeText(JSON.stringify(report, null, 2));
    toast('诊断报告已复制到剪贴板');
  } catch {
    toast('复制失败', true);
  }
});

const es = new EventSource('/api/events');
es.onmessage = (ev) => {
  try {
    const m = JSON.parse(ev.data);
    const s = m && m.data ? m.data : m;
    if (s && s.ts) render(s);
  } catch {}
};

function pollNow() {
  fetch('/api/status')
    .then((r) => r.json())
    .then((r) => r.data && render(r.data))
    .catch(() => {});
}

pollNow();
checkBackend();
setInterval(checkBackend, 10000);
window.addEventListener('resize', () => status && renderChart(status.traffic?.history));

// Campus credentials only cross the native WebView2 bridge, never localhost HTTP.
const campusDialog = $('#campusDialog');
const campusBridge = window.chrome?.webview;
const campusKinds = { auto: '自动识别', srun: '深澜 SRUN', drcom: 'Dr.COM', ruijie: '锐捷' };
let campusData = { profiles: [] };
let campusEditId = '';
let campusRendered = '';

function campusSend(cmd, data = {}) {
  if (!campusBridge) {
    $('#campusState').textContent = '请在 kitewifi 桌面窗口中管理校园网';
    $('#campusAdd').disabled = $('#campusPreset').disabled = true;
    return;
  }
  campusBridge.postMessage(JSON.stringify({ cmd, ...data }));
}

function renderCampus(data) {
  campusData = data;
  const profiles = data.profiles;
  const selected = profiles.find(p => p.id === data.current);
  const wait = data.seconds ? ' · ' + data.seconds + ' 秒后重试' : '';
  $('#campusState').textContent = data.error || (selected ? selected.name + ' · ' : '') + data.status + wait;
  $('#campusNetwork').textContent = data.ssid ? '当前 Wi-Fi  ·  ' + data.ssid : '';
  $('#campusDot').classList.toggle('online', data.status.startsWith('已联网'));
  $('#campusLog').textContent = data.logs.join('\n') || '暂无连接记录';
  $('#campusCount').textContent = profiles.filter(p => p.enabled).length + ' / ' + profiles.length + ' 已启用';
  $('#campusEmpty').hidden = profiles.length > 0;
  const key = JSON.stringify([profiles, data.current, data.status, data.discovered]);
  if (key === campusRendered) return;
  campusRendered = key;
  const rows = $('#campusRows');
  rows.replaceChildren();
  profiles.forEach((p, i) => {
    const row = document.createElement('div');
    row.className = 'campus-row';
    const label = document.createElement('label');
    label.className = 'campus-switch';
    const toggle = document.createElement('input');
    toggle.type = 'checkbox';
    toggle.className = 'switch';
    toggle.checked = !!p.enabled;
    toggle.setAttribute('aria-label', '启用 ' + p.name);
    toggle.onchange = () => { campusRendered = ''; campusSend('toggle', { id: p.id }); };
    label.append(toggle);
    const item = document.createElement('div');
    item.className = 'campus-item';
    const title = document.createElement('strong');
    const badge = document.createElement('span');
    badge.className = 'badge';
    badge.textContent = p.id === data.current ? data.status : p.enabled ? '等待匹配' : '已停用';
    title.append(p.name, badge);
    const details = document.createElement('span');
    details.className = 'muted small';
    details.textContent = [p.ssid || p.url.split('?')[0], campusKinds[p.kind], p.retry + ' 秒重试',
      p.hotspot ? '联网后开热点' : '不自动开热点'].join('  ·  ');
    item.append(title, details);
    const actions = document.createElement('div');
    actions.className = 'campus-actions';
    const button = (text, fn) => {
      const b = document.createElement('button');
      b.type = 'button';
      b.className = 'ghost-btn small';
      b.textContent = text;
      b.onclick = fn;
      actions.append(b);
    };
    const run = cmd => campusSend(cmd, { id: p.id });
    if (i) button('上移', () => run('up'));
    button('测试连接', () => run('test'));
    if (p.url) button('浏览器登录', () => run('login'));
    button(!p.url && p.id === data.current && data.discovered ? '确认门户' : '编辑', () => editCampus(p));
    button('复制', () => editCampus({ ...p, id: '', enabled: 0, name: p.name.slice(0, 36) + ' 副本' }));
    button('删除', () => {
      if (confirm('删除「' + p.name + '」及其保存的密码？')) run('delete');
    });
    row.append(label, item, actions);
    rows.append(row);
  });
}

campusBridge?.addEventListener('message', ({ data }) => {
  if (!data?.campus) return;
  if (data.cmd === 'save') {
    $('#cSave').disabled = false;
    if (data.error) campusError(data.error);
    else {
      campusDialog.close();
      toast('校园网配置已保存');
    }
  } else if (data.error && data.cmd !== 'state') toast(data.error, true);
  renderCampus(data);
});
setInterval(() => {
  if (currentView === 'campus' && !document.hidden && !campusDialog.open) campusSend('state');
}, 1000);

function campusError(message) {
  $('#cError').textContent = message;
  $('#cError').hidden = !message;
}
function campusFields() {
  const kind = $('#cKind').value;
  $('#cAcField').hidden = !['auto', 'srun'].includes(kind);
  $('#cServiceField').hidden = !['auto', 'ruijie'].includes(kind);
}
function editCampus(p = {}) {
  campusEditId = p.id || '';
  $('#campusForm').reset();
  $('#campusTitle').textContent = p.id ? '编辑校园网' : '新增校园网';
  $('#cName').value = p.name || '';
  $('#cSsid').value = p.ssid || '';
  $('#cKind').value = p.kind || 'auto';
  $('#cUrl').value = p.url || '';
  $('#cAc').value = p.ac || '';
  $('#cService').value = p.service || '';
  $('#cUser').value = p.user || '';
  $('#cPassword').required = !p.id;
  $('#cPassword').type = 'password';
  $('#cPassword').placeholder = p.id ? '留空保留原密码' : '认证密码';
  $('#cShow').textContent = '显示';
  $('#cRetry').value = p.retry ?? 30;
  $('#cHotspot').checked = !!p.hotspot;
  $('#cEnabled').checked = p.enabled !== 0;
  $('#cHere').disabled = !campusData.ssid;
  const found = p.id && p.id === campusData.current && !p.url && campusData.discovered;
  $('#cFound').hidden = !found;
  $('#cFound').textContent = found ? '使用检测到的地址  ' + found : '';
  $('#cFound').onclick = () => { $('#cUrl').value = found; };
  $('#cSave').disabled = false;
  campusFields();
  campusError('');
  campusDialog.showModal();
}
$('#campusAdd').onclick = () => editCampus();
$('#campusPreset').onclick = () => editCampus({
  name: '黑龙江八一农垦大学', kind: 'srun', ac: '2', url: 'http://10.252.102.21/?ac_id=2',
});
$('#cHere').onclick = () => { $('#cSsid').value = campusData.ssid; };
$('#cKind').onchange = campusFields;
$('#cCancel').onclick = () => campusDialog.close();
campusDialog.onclose = () => { $('#cPassword').value = ''; };
$('#cShow').onclick = () => {
  const password = $('#cPassword');
  password.type = password.type === 'text' ? 'password' : 'text';
  $('#cShow').textContent = password.type === 'password' ? '显示' : '隐藏';
};
$('#campusForm').onsubmit = event => {
  event.preventDefault();
  const value = id => $('#' + id).value.trim();
  const ssid = $('#cSsid').value;
  let url = value('cUrl');
  if (!ssid.trim() && !url) return campusError('Wi-Fi 名称和认证网址至少填写一项');
  if (new TextEncoder().encode(ssid).length > 32) return campusError('Wi-Fi 名称最多 32 字节');
  if (url) {
    try {
      const u = new URL(url.includes('://') ? url : 'http://' + url);
      if (!['http:', 'https:'].includes(u.protocol) || u.username || u.password || u.hash ||
          [...u.searchParams.keys()].some(k => /pass|token|secret|account|username|cookie/i.test(k))) {
        return campusError('请填写不含账号、密码和令牌的 HTTP 或 HTTPS 门户地址');
      }
      if (u.pathname.includes('srun_portal_success')) {
        const ac = u.searchParams.get('ac_id');
        if (ac) $('#cAc').value = ac;
        url = u.origin + '/';
      } else url = u.href;
    } catch { return campusError('认证网址格式有误'); }
  }
  $('#cSave').disabled = true;
  campusSend('save', {
    id: campusEditId || crypto.randomUUID().replaceAll('-', ''),
    name: value('cName'), ssid, url, kind: value('cKind'), ac: value('cAc'),
    service: value('cService'), user: value('cUser'), password: $('#cPassword').value,
    retry: Number(value('cRetry')), hotspot: Number($('#cHotspot').checked),
    enabled: Number($('#cEnabled').checked),
  });
};

// Local programs share a rule by full executable path, never by a transient PID.
let appsData, editingApp, appsPending = false, appsDirty = false;
const appKey = path => path.toLowerCase();
const appIcons = new Map();
const visibleIcons = new IntersectionObserver(entries => {
  for (const entry of entries) {
    if (!entry.isIntersecting) continue;
    const box=entry.target, path=box.dataset.path;
    visibleIcons.unobserve(box);
    if (!appIcons.has(path)) {
      appIcons.set(path,fetch('/api/app-icon',{method:'POST',headers:{'Content-Type':'application/json'},
        body:JSON.stringify({pid:Number(box.dataset.pid)})}).then(r=>r.arrayBuffer()).catch(()=>null));
    }
    appIcons.get(path).then(bytes=>{
      if (bytes?.byteLength!==24*24*4 || !box.isConnected) return;
      const canvas=document.createElement('canvas');
      canvas.width=canvas.height=24;
      canvas.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(bytes),24),0,0);
      box.replaceChildren(canvas);
    });
  }
});
let appsFilter='all';
const appFilters={
  all:()=>true, favorites:a=>a.favorite, blocked:a=>a.block,
  rules:a=>a.saved, live:a=>a.rx+a.tx>0,
};
for(const item of document.querySelectorAll('#appsFilter [data-filter]')){
  item.dataset.label=item.textContent;
  item.onclick=()=>{appsFilter=item.dataset.filter;drawApps();};
}
$('#restoreApps').onclick=()=>{
  const {rules,revision}=appsData.policy;
  const count=rules.filter(r=>r.block).length;
  if(count && confirm('恢复全部 '+count+' 个已禁用应用的联网权限？限速和优先级会保留。'))
    refreshApps({action:'restoreAll',revision});
};
function setProfile(a,note,favorite) {
  return refreshApps({action:'profile',pid:a.pid,path:a.path,note:note||'',favorite:Number(!!favorite)});
}
function drawApps() {
  if (!appsData) return;
  const {policy, processes, traffic, admin, fresh, errorCode, unknown, dropped} = appsData;
  const byPath = new Map();
  function get(path) {
    const key = appKey(path);
    if (!byPath.has(key)) byPath.set(key, {path,name:path.split('\\').pop(),count:0,
      up:0,down:0,priority:3,block:0,total:0,rx:0,tx:0});
    return byPath.get(key);
  }
  for (const p of processes) {const row=get(p.path);row.pid=p.pid;row.count++;}
  for (const r of policy.rules) Object.assign(get(r.path), r, {saved:true});
  for (const item of appsData.profiles||[]) Object.assign(get(item.path),item);
  for (const t of traffic) Object.assign(get(t.path), {tx:t.up,rx:t.down,total:t.total});
  const sort=$('#appsSort').value,q=appKey($('#appsSearch').value.trim());
  const known=[...byPath.values()].filter(a => a.count || a.saved || a.note || a.favorite);
  const matches=known.filter(a => appKey(a.path+' '+(a.note||'')).includes(q));
  for(const item of document.querySelectorAll('#appsFilter [data-filter]')){
    const key=item.dataset.filter;
    item.setAttribute('aria-pressed',String(key===appsFilter));
    item.textContent=item.dataset.label+' '+matches.filter(appFilters[key]).length;
  }
  const rows=matches.filter(appFilters[appsFilter]);
  $('#restoreApps').hidden=!admin || appsFilter!=='blocked' || !rows.length || !!q;
  rows.sort((a,b) => (sort==='total'? b.total-a.total:sort==='speed'?b.rx+b.tx-a.rx-a.tx:0) ||
    a.name.localeCompare(b.name));
  $('#appsCount').textContent=rows.length;
  $('#appsOn').checked=!!policy.enabled;
  $('#appsOn').disabled=!admin;
  if (!appsDirty) {$('#poolDown').value=policy.down;$('#poolUp').value=policy.up;}
  for (const input of $('#appsPool').elements) input.disabled=!admin;
  const state=$('#appsState');
  state.classList.toggle('live',!!(admin && policy.enabled && fresh && !errorCode));
  state.textContent=!admin?'可编辑备注和收藏 · 网络管控需要管理员权限':!policy.enabled?'管理已关闭 · 规则已保留':
    !fresh?'正在等待引擎确认 · 若持续无响应，请检查 WinDivert 驱动':
    errorCode?'部分规则可能未生效 · 系统错误 '+errorCode:'管理中 · '+policy.rules.length+' 条规则';
  const box=$('#appsRows');
  visibleIcons.disconnect();
  const fragment=document.createDocumentFragment();
  for (const a of rows) {
    const row=document.createElement('div');
    row.className='apps-grid';
    row.innerHTML='<div class="app-id"><b></b><span><strong></strong><small></small></span></div>'+
      '<div><span style="color:var(--down)"></span><small style="color:var(--up)"></small></div>'+
      '<span></span><span></span><div class="app-line"><button class="ghost-btn">设置</button><button class="ghost-btn"></button></div>';
    row.title=a.path;
    row.querySelector('b').textContent=a.name[0].toUpperCase();
    if (a.pid) {
      const icon=row.querySelector('b');
      icon.dataset.path=a.path;icon.dataset.pid=a.pid;
      visibleIcons.observe(icon);
    }
    const star=document.createElement('button');
    star.className='app-star';star.textContent=a.favorite?'★':'☆';
    star.title=a.favorite?'取消收藏':'添加收藏';
    star.setAttribute('aria-label',star.title+' '+a.name);
    star.setAttribute('aria-pressed',String(!!a.favorite));
    star.onclick=()=>setProfile(a,a.note,!a.favorite);
    row.firstChild.prepend(star);
    row.querySelector('strong').textContent=a.note?a.note+' · '+a.name:a.name;
    row.title=(a.note?a.note+'\n':'')+a.path;
    row.querySelector('small').textContent=(a.count?a.count+' 个进程':'未运行')+' · '+fmtRate(a.total).replace('/s','');
    row.children[1].firstChild.textContent='↓ '+fmtRate(a.rx);
    row.children[1].lastChild.textContent='↑ '+fmtRate(a.tx);
    row.children[2].textContent=(a.down||'不限')+' / '+(a.up||'不限');
    row.children[3].textContent='P'+a.priority;
    const [edit,block]=row.querySelectorAll('.ghost-btn');
    block.disabled=!admin;
    block.textContent=a.block?'恢复联网':'禁用';
    block.classList.toggle('restore-app',!!a.block);
    block.classList.toggle('danger-ghost',!a.block);
    block.title=a.block?'允许联网':'禁止联网（包括局域网）';
    block.onclick=()=>refreshApps({...a,action:'rule',block:a.block?0:1});
    edit.onclick=()=>{
      editingApp=a;
      $('#appName').textContent=a.name;
      $('#appMemo').value=a.note||'';
      for(const id of ['#appDown','#appUp','#appPriority','#appClear']) $(id).disabled=!admin;
      $('#appPath').textContent=a.path;
      $('#appClear').hidden=!a.saved;
      $('#appDown').value=a.down;$('#appUp').value=a.up;$('#appPriority').value=a.priority;
      $('#appEdit').showModal();
    };
    fragment.append(row);
  }
  if (!rows.length) fragment.append('没有符合条件的应用');
  box.replaceChildren(fragment);
  $('#appsNote').textContent='系统关键进程不参与管理。未识别流量 '+fmtRate(unknown).replace('/s','')+
    ' · 队列丢包 '+dropped+' · 本机代理流量可能归到代理进程。';
}
async function refreshApps(body={}) {
  if (appsPending) {
    if(body.action) {await appsPending;return refreshApps(body);}
    return;
  }
  appsPending=(async()=>{
    try {
      const result=await api('/api/apps',{method:'POST',body:JSON.stringify(body)});
      if(!result.ok || !result.policy) throw Error(result.error||'应用管理服务不可用');
      appsData=result;
      if(body.action==='settings') appsDirty=false;
      drawApps();
      if(body.action==='profile') toast('应用信息已保存');
      else if(body.action) toast(result.policy.enabled?'已保存，正在核对执行状态':'已保存 · 启用管理后执行');
      return true;
    } catch(e) {
      $('#appsState').classList.remove('live');
      $('#appsState').textContent=e.message;
      if(body.action) toast(e.message,true);
      return false;
    }
  })();
  try {return await appsPending;} finally {appsPending=false;}
}
function savePool(enabled) {
  if (!$('#appsPool').reportValidity()) return drawApps();
  return refreshApps({action:'settings',enabled:Number(enabled),down:+$('#poolDown').value,up:+$('#poolUp').value});
}
$('#appsPool').oninput=()=>{appsDirty=true;};
$('#appsPool').onsubmit=e=>{e.preventDefault();savePool($('#appsOn').checked);};
$('#appsOn').onchange=e=>savePool(e.target.checked);
$('#appCancel').onclick=()=>$('#appEdit').close();
$('#appClear').onclick=async()=>{
  if(await refreshApps({...editingApp,action:'delete'})) $('#appEdit').close();
};
$('#appForm').onsubmit=async e=>{
  e.preventDefault();
  const a=editingApp,note=$('#appMemo').value.trim();
  const down=+$('#appDown').value,up=+$('#appUp').value,priority=+$('#appPriority').value;
  const memoChanged=note!==(a.note||'');
  const ruleChanged=down!==a.down || up!==a.up || priority!==a.priority;
  // Save rules before clearing the last profile of a stopped application.
  if(appsData.admin && (ruleChanged || (!memoChanged && !a.saved)) &&
      !await refreshApps({action:'rule',path:a.path,pid:a.pid,down,up,priority,block:a.block})) return;
  if(memoChanged && !await setProfile(a,note,a.favorite)) return;
  $('#appEdit').close();
};
for(const id of ['#appsSearch','#appsSort']) $(id).oninput=drawApps;
setInterval(()=>{if(currentView==='apps' && !document.hidden && !$('#appEdit').open) refreshApps();},1500);

let fileBusy=false,fileActive=false,filePolling=false,fileRevision=0,fileExpiry=0;
let shareLoaded=false,manualPasswordRequired=false;
const fsAuto=$('#fsAuto'),fsPass=$('#fsPass'),fsInclude=$('#fsInclude'),fsTimed=$('#fsTimed');
function newSharePassword(){
  const alphabet='ABCDEFGHJKLMNPQRSTUVWXYZ23456789';
  return Array.from(crypto.getRandomValues(new Uint8Array(8)),n=>alphabet[n%alphabet.length]).join('');
}
function passwordMode(){
  fsPass.readOnly=fsAuto.checked||fileActive;
  $('#fsGenerate').hidden=!fsAuto.checked||fileActive;
  fsInclude.disabled=fileActive||!fsAuto.checked;
  if(!fsAuto.checked)fsInclude.checked=false;
}
function resetSharePassword(){
  fsPass.type='password';$('#fsReveal').textContent='显示';
  fsPass.value=fsAuto.checked?newSharePassword():'';
  passwordMode();
}
fsAuto.onchange=()=>{manualPasswordRequired=false;resetSharePassword();};
$('#fsGenerate').onclick=()=>{fsPass.value=newSharePassword();};
$('#fsReveal').onclick=()=>{
  fsPass.type=fsPass.type==='password'?'text':'password';
  $('#fsReveal').textContent=fsPass.type==='password'?'显示':'隐藏';
};
$('#fsCopyPass').onclick=async()=>{
  if(!fsPass.value)return toast('没有可复制的密码',true);
  try{await navigator.clipboard.writeText(fsPass.value);toast('密码已复制');}
  catch{toast('请显示密码后手动复制',true);}
};
resetSharePassword();
fsTimed.onchange=()=>{$('#fsTimeOptions').hidden=!fsTimed.checked;};
$('#fsDuration').onchange=()=>{$('#fsCustomRow').hidden=$('#fsDuration').value!=='custom';};
function showShareTime(){
  const label=$('#fsCountdown');
  label.hidden=!fileExpiry;
  if(!fileExpiry)return;
  const seconds=Math.max(0,Math.ceil((fileExpiry-Date.now())/1000));
  label.textContent=seconds?'将在 '+Math.floor(seconds/60)+' 分 '+seconds%60+' 秒后自动停止分享':'分享时间已到';
}
setInterval(showShareTime,1000);
const fsMode=$('#fsMode');
function updateScope(){
  const single=fsMode.value==='folder',all=fsMode.value==='all';
  $('#fsUploadHint').textContent='关闭时，对方只能浏览和下载。开启后，对方可以把文件发到'+(single?'共享文件夹':'当前用户主目录')+'下的「kitewifi 收件箱」，不能覆盖或删除已有文件。';
  $('#fsSingle').hidden=!single;
  $('#fsMulti').hidden=single;
  $('#fsPass').placeholder=single?'可选，留空时凭链接访问':'必填，至少 6 位临时密码';
  for(const box of document.querySelectorAll('#fsDisks input')){
    if(all&&!box.disabled)box.dataset.previous=String(box.checked);
    if(!all&&box.disabled)box.checked=box.dataset.previous==='true';
    box.disabled=all;if(all)box.checked=true;
  }
}
fsMode.onchange=updateScope;
async function fileCommand(action){
  const polling=action==='status';
  if(fileBusy||(polling&&filePolling))return;
  if(polling)filePolling=true;
  else{fileBusy=true;fileRevision++;}
  const revision=fileRevision;
  const toggle=$('#fsToggle'),net=$('#fsAddress'),upload=$('#fsUpload'),pass=$('#fsPass');
  if(!polling)toggle.disabled=true;
  try{
    const body={action};
    if(action==='start'){
      if(manualPasswordRequired&&!fsAuto.checked&&!pass.value)throw Error('上次使用了手动密码，请重新输入或勾选自动生成临时密码');
      const duration=$('#fsDuration').value;
      body.custom=Number(duration==='custom');
      const minutes=fsTimed.checked?Number(duration==='custom'?$('#fsMinutes').value:duration):0;
      if(fsTimed.checked&&(!Number.isInteger(minutes)||minutes<1||minutes>1440))throw Error('请输入 1 到 1440 之间的整数分钟数');
      Object.assign(body,{generated:Number(fsAuto.checked),includePassword:Number(fsAuto.checked&&fsInclude.checked),durationSeconds:minutes*60});
      const drives=Array.from(document.querySelectorAll('#fsDisks input:checked'),x=>x.value).join('');
      if(fsMode.value==='drives'&&!drives)throw Error('请勾选要分享的磁盘');
      if(fsMode.value!=='folder'&&Array.from(pass.value.trim()).length<6)throw Error('磁盘分享需要至少 6 位临时密码');
      Object.assign(body,{address:net.value,password:pass.value,upload:Number(upload.checked),mode:fsMode.value,drives,
        exclude:$('#fsExclude').value.split(/\r?\n/).map(x=>x.trim()).filter(Boolean).join('|')});
    }
    const data=await api('/api/share',{method:'POST',body:JSON.stringify(body)});
    if(revision!==fileRevision)return;
    if(!data.ok||data.error)throw Error(data.error||'分享服务不可用');
    const s=data.status,was=fileActive;
    fileActive=!!s;
    if(action!=='status'||was!==fileActive)$('#fsError').textContent=data.warning||'';
    const saved=!shareLoaded&&data.last;
    shareLoaded=true;
    if(saved){
      fsMode.value=saved.Mode;
      $('#fsExclude').value=saved.Exclude.split('|').join('\n');
      fsAuto.checked=saved.Generated;
      manualPasswordRequired=saved.ManualPassword;
      resetSharePassword();
      fsInclude.checked=saved.Generated&&saved.IncludePassword;
      upload.checked=saved.Upload;
      fsTimed.checked=saved.DurationSeconds>0;
      if(fsTimed.checked){
        const minutes=saved.DurationSeconds/60;
        $('#fsDuration').value=saved.Custom?'custom':String(minutes);
        if(saved.Custom)$('#fsMinutes').value=minutes;
      }
      fsTimed.onchange();$('#fsDuration').onchange();
    }
    if(action==='start'&&s)manualPasswordRequired=!fsAuto.checked&&!!body.password;
    if(!data.stopped){
      const previous=saved?.Address||net.value;
      const hot=status?.active&&status?.hotspotNic?.ipv4;
      const choices=(data.addresses||[]).map(ip=>new Option((ip.split('/')[0]===hot?'本机热点 · ':'局域网 · ')+ip,ip));
      const loop='127.0.0.1/32';
      net.replaceChildren(new Option('仅本机，不开放局域网',loop),...choices);
      const preferred=[hot,status?.uplinkNic?.ipv4,'192.168.137.1'].map(a=>choices.find(o=>o.value.split('/')[0]===a)).find(Boolean);
      net.value=s?choices.find(o=>s.URL.startsWith('http://'+o.value.split('/')[0]+':'))?.value||loop:
        previous||preferred?.value||choices[0]?.value||loop;
      if(!net.value)net.value=loop;
      $('#fsFolder').textContent=data.chosen||'尚未选择';
      if(s)fsMode.value=data.mode||'folder';
      if(!was){
        if(s)$('#fsExclude').value=(data.excluded||'').split('|').join('\n');
        const checked=s?Array.from(data.letters||''):saved?Array.from(saved.Drives):Array.from(document.querySelectorAll('#fsDisks input:checked'),x=>x.value);
        $('#fsDisks').replaceChildren(...(data.drives||[]).map(d=>{
          const label=document.createElement('label'),box=document.createElement('input');
          box.type='checkbox';box.value=d.Letter;box.checked=checked.includes(d.Letter);
          label.append(box,d.Letter+': '+d.Name+' · '+Math.round(d.Capacity/1073741824)+' GB');return label;
        }));
        updateScope();
      }
    }
    if(s&&!was){
      fsAuto.checked=!!s.TemporaryPassword;
      pass.value=s.TemporaryPassword||'';
      fsInclude.checked=!!s.IncludePassword;
      upload.checked=!!s.Upload;
      fsTimed.checked=!!s.ExpiresAt;fsTimed.onchange();
      passwordMode();
    }else if(!s&&(was||data.stopped)){
      resetSharePassword();
    }
    if(was!==fileActive){
      for(const control of $('#fsConfig').querySelectorAll('input,select,button,textarea')){
        if(!['fsReveal','fsCopyPass','fsPass'].includes(control.id))control.disabled=fileActive;
      }
      passwordMode();
      if(!fileActive)updateScope();
      if(fileActive&&!fsAuto.checked)pass.placeholder=body.password?'已设置手动密码':'手动密码不会在此回显';
      $('#fsCopyPass').hidden=$('#fsReveal').hidden=fileActive&&!fsAuto.checked;
      $('#fsDuration').parentElement.hidden=fileActive;
      $('#fsCustomRow').hidden=fileActive||$('#fsDuration').value!=='custom';
      toggle.textContent=s?'停止分享':'开启分享';
    }
    fileExpiry=s?.ExpiresAt||0;showShareTime();
    $('#fsState').textContent=s?(s.Upload?'允许上传 · kitewifi 收件箱':'只读分享中'):'未开启';
    $('#fsCode').hidden=!s;
    $('#fsLan').hidden=!s||s.URL===s.LocalURL;
    const fragment=s?.IncludePassword&&s.TemporaryPassword?'#pw='+encodeURIComponent(s.TemporaryPassword):'';
    $('#fsLocal').textContent=(s?.LocalURL||'')+fragment;
    const url=$('#fsUrl');
    if(s&&url.textContent!==s.URL+fragment){
      url.textContent=s.URL+fragment;
      const qr=window.qrcodegen.QrCode,c=qr.encodeText(url.textContent,qr.Ecc.MEDIUM),canvas=$('#fsQr');
      canvas.width=canvas.height=(c.size+8)*8;
      const ctx=canvas.getContext('2d');ctx.fillStyle='white';ctx.fillRect(0,0,canvas.width,canvas.height);
      ctx.fillStyle='black';
      for(let y=0;y<c.size;y++)for(let x=0;x<c.size;x++)if(c.getModule(x,y))ctx.fillRect((x+4)*8,(y+4)*8,8,8);
    }
    if(!s)url.textContent='';
    $('#fsCount').textContent=s?'在线地址 '+s.Online+' · 最近 30 条':'';
    const rows=$('#fsRows');rows.textContent='暂无传输记录';
    if(s?.Transfers?.length){
      rows.replaceChildren();
      for(const t of s.Transfers){
        const row=document.createElement('div'),info=document.createElement('small');
        row.textContent=t.Name+' · '+t.Client;
        info.textContent=t.State+' · '+fmtRate(t.Bytes).replace('/s','')+(t.State.endsWith('中')?' · '+fmtRate(t.Bytes*1000/Math.max(1,Date.now()-t.Started)):'');
        row.append(info);rows.append(row);
      }
    }
  }catch(e){if(revision===fileRevision)$('#fsError').textContent=e.message;}
  finally{if(polling)filePolling=false;else{fileBusy=false;toggle.disabled=false;}}
}
$('#fsChoose').onclick=()=>fileCommand('choose');
$('#fsCopyLocal').onclick=async()=>{try{await navigator.clipboard.writeText($('#fsLocal').textContent);toast('本机链接已复制');}catch{toast('请手动复制本机链接',true);}};
$('#fsCopy').onclick=async()=>{try{await navigator.clipboard.writeText($('#fsUrl').textContent);toast('分享链接已复制');}catch{toast('请手动复制分享链接',true);}};
$('#fsToggle').onclick=()=>fileCommand(fileActive?'stop':'start');
setInterval(()=>{if(currentView==='files'&&fileActive&&!document.hidden)fileCommand('status');},1800);

// The native updater owns the network job, even after this dialog is closed.
(() => {
  const dialog=$('#updateDialog'),auto=$('#updateAuto'),kind=$('#updateKind');
  const source=$('#updateSource'),mirror=$('#updateMirror'),badge=$('#topVer');
  const automatic=$('#updateAutomatic'),prompt=$('#installPrompt');
  automatic.checked=localStorage.getItem('autoDownload')==='on';
  automatic.onchange=()=>{
    localStorage.setItem('autoDownload',automatic.checked?'on':'off');
    if(automatic.checked){auto.checked=true;auto.onchange();}
  };
  let current, timer, sequence=0, chosen=false;
  const bytes=n=>fmtRate(n).replace('/s','');
  auto.checked=localStorage.getItem('updateAuto')!=='off';
  auto.onchange=()=>localStorage.setItem('updateAuto',auto.checked?'on':'off');
  source.value=localStorage.getItem('updateSource')||'0';
  mirror.value=localStorage.getItem('updateMirror')||'';
  mirror.hidden=source.value!=='4';
  function draw(s) {
    const busy=['checking','downloading'].includes(s.phase);
    const active=s.phase==='downloading',done=s.phase==='ready';
    const ignored=s.latest===localStorage.getItem('ignoredVersion');
    const notify=s.newer && !ignored;
    badge.classList.toggle('has-update',notify);
    badge.textContent=s.current+(notify?' ↑':'');
    badge.title=notify?'发现新版本 '+s.latest:'检查软件更新';
    $('#updateVersion').textContent='当前 v'+s.current+(s.latest?'  ·  正式版 v'+s.latest:'');
    const status=s.phase==='checking'?'正在查询 GitHub…':s.phase==='idle'?'点击检查更新获取最新正式版。':
      s.phase==='checked'?(s.newer?'发现新版本':s.latest===s.current?'已是最新版本':'当前版本高于已发布的正式版'):s.message;
    $('#updateStatus').textContent=(s.cached?'正在使用上次验证的版本信息 · ':'')+status;
    $('#updateAvailable').hidden=!s.newer;
    $('#updateCheck').disabled=busy;
    $('#updateCancel').hidden=!busy;
    $('#updateCancel').textContent=active?'取消下载':'取消检查';
    if (!s.newer) return;
    if(!chosen) kind.value=s.files[1].size && (s.installed || !s.files[0].size)?'1':'0';
    if(active || done) kind.value=s.files[1].name===s.file?'1':'0';
    for(const opt of kind.options) opt.disabled=!s.files[+opt.value].size;
    if (!s.files[+kind.value].size) kind.value=s.files[0].size?'0':'1';
    const pkg=s.files[+kind.value];
    $('#updateFilename').textContent=pkg.name+' · '+bytes(pkg.size);
    $('#releaseNotes').textContent=s.notes||'此版本没有提供更新说明。';
    $('#updateIgnore').textContent=ignored?'恢复提醒':'忽略此版本';
    $('#updateIgnore').disabled=busy;
    kind.disabled=source.disabled=mirror.disabled=busy;
    $('#updateDownload').hidden=busy||done;
    $('#updateDownload').textContent=s.phase==='error'?'重试下载':'下载更新';
    $('#updateProgress').hidden=!active;
    $('#updateProgress').value=s.total?s.bytes*100/s.total:0;
    $('#updateFolder').hidden=!done;
    $('#updateInstall').hidden=!done || kind.value!=='1';
    $('#updateTransfer').textContent=active?(s.source+'  '+bytes(s.bytes)+' / '+bytes(s.total)+'  '+
      fmtRate(s.speed)+(s.speed?'  约剩 '+Math.ceil((s.total-s.bytes)/s.speed)+' 秒':'')):
      done?'请在目录中手动运行 '+s.file+'。更新前请先退出旧版本。':'';
    if(done)kind.disabled=source.disabled=mirror.disabled=true;
  }
  let checking=false;
  function promptIfReady(){
    if(current?.phase!=='ready' || document.hidden || prompt.open ||
        localStorage.getItem('pendingInstall')!==current.file)return;
    localStorage.removeItem('pendingInstall');
    $('#installMessage').textContent='v'+current.latest+' 已通过校验。安装可能关闭当前程序，是否现在启动安装？';
    prompt.showModal();
  }
  document.addEventListener('visibilitychange',promptIfReady);
  $('#installLater').onclick=()=>prompt.close();
  $('#installNow').onclick=()=>{prompt.close();request('install',{version:current.latest});};
  $('#updateInstall').onclick=()=>request('install',{version:current.latest});
  async function request(action,extra={}) {
    if(action==='check')checking=true;
    if(action==='cancel')checking=false;
    clearTimeout(timer);
    const id=++sequence;
    try{
      const s=await api('/api/updates',{method:'POST',body:JSON.stringify({action,...extra})});
      if(id!==sequence)return;
      if(!s.ok || !s.phase)throw Error(s.error||'更新服务不可用');
      current=s;
      draw(s);
      if(['checking','downloading'].includes(s.phase))timer=setTimeout(()=>request('status'),500);
      if(action==='check')localStorage.setItem('lastUpdateCheck',Date.now());
      if(checking && s.phase!=='checking'){
        checking=false;
        if(s.phase==='checked' && automatic.checked && s.newer && !s.cached &&
            s.latest!==localStorage.getItem('ignoredVersion') && s.files[1].size){
          localStorage.setItem('pendingInstall',s.files[1].name);
          return request('download',{version:s.latest,kind:1,source:+source.value,mirror:mirror.value.trim()});
        }
      }
      if(['error','canceled','idle'].includes(s.phase))localStorage.removeItem('pendingInstall');
      promptIfReady();
    }catch(e){
      if(id===sequence){
        checking=false;
        if(action==='download')localStorage.removeItem('pendingInstall');
        $('#updateStatus').textContent=e.message;
        $('#updateCheck').disabled=false;
        if(dialog.open)toast(e.message,true);
      }
    }
  }
  function open(check) {
    if (!dialog.open)dialog.showModal();
    if(current)draw(current);
    request(check && (!current || !['ready','downloading','checking','checked'].includes(current.phase))?'check':'status');
  }
  $('#updatesOpen').onclick=()=>{
    if(!dialog.open)dialog.showModal();
    request(['ready','downloading','checking'].includes(current?.phase)?'status':'check');
  };
  badge.onclick=()=>open(true);
  $('#updateClose').onclick=()=>dialog.close();
  $('#updateCheck').onclick=()=>request('check');
  $('#updateCancel').onclick=()=>request('cancel');
  $('#updateFolder').onclick=()=>request('folder');
  $('#updateIgnore').onclick=()=>{
    if(current.latest===localStorage.getItem('ignoredVersion'))localStorage.removeItem('ignoredVersion');
    else localStorage.setItem('ignoredVersion',current.latest);
    draw(current);
  };
  kind.onchange=()=>{chosen=true;draw(current);};
  source.onchange=()=>{
    mirror.hidden=source.value!=='4';
    localStorage.setItem('updateSource',source.value);
  };
  $('#updateDownload').onclick=()=>{
    const prefix=mirror.value.trim();
    if(source.value==='4'){
      if(!/^https:\/\/[a-z0-9.-]+(?::\d+)?(?:\/[\w.~/-]*)?$/i.test(prefix))return toast('请输入 HTTPS 镜像前缀',true);
      localStorage.setItem('updateMirror',prefix);
    }
    request('download',{version:current.latest,kind:+kind.value,source:+source.value,mirror:prefix});
  };
  const due=Date.now()-Number(localStorage.getItem('lastUpdateCheck')||0)>86400000;
  request('status').then(()=>{
    if(current?.phase==='idle' && auto.checked && due)request('check');
  });
})();
