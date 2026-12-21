(() => {
  const style = document.createElement('style');
  style.textContent = `
    #monitorPage{position:fixed;inset:62px 0 0;overflow:auto;background:#f4f7fb;padding:22px 24px;display:none;z-index:5}
    body.monitor-page-active #monitorPage{display:block}
    body.monitor-page-active #workspace,body.monitor-page-active #home{display:none}
    body.monitor-page-active #modeMonitor{color:var(--blue);background:#fff;box-shadow:0 2px 8px #2437521c}
    .monitor-shell{max-width:1280px;margin:0 auto;display:grid;gap:16px}
    .monitor-summary{display:flex;align-items:center;gap:14px;flex-wrap:wrap;padding:18px 20px;border:1px solid var(--line);border-radius:14px;background:#fff;box-shadow:var(--shadow)}
    .monitor-summary h1{margin:0;font-size:20px}.monitor-overall{padding:6px 12px;border-radius:999px;font-weight:750;font-size:12px}.monitor-overall.ok{background:#e8f8ef;color:#14845c}.monitor-overall.warn{background:#fff5df;color:#a86700}.monitor-overall.error{background:#ffeded;color:#c63131}.monitor-overall.stale{background:#edf1f6;color:#627084}
    .monitor-counts{display:flex;gap:8px;margin-left:auto;flex-wrap:wrap}.monitor-counts span{padding:6px 9px;border-radius:8px;background:#f2f5f9;color:var(--muted);font-size:12px}.monitor-counts b{color:var(--ink);margin-left:3px}
    .monitor-overview{border:1px solid var(--line);border-radius:12px;background:#fff;box-shadow:0 3px 14px #2437520d;padding:15px}.monitor-overview-head{display:flex;align-items:center;gap:10px;flex-wrap:wrap;margin-bottom:12px}.monitor-overview-head h2{margin:0;font-size:15px}.monitor-overview-head small{color:var(--muted);font-size:11px}.monitor-issue-summary{margin-left:auto;color:var(--muted);font-size:12px}.monitor-issue-summary b{color:var(--ink)}.monitor-issues{display:flex;gap:7px;flex-wrap:wrap;margin:0 0 13px}.monitor-issue{display:inline-flex;align-items:center;gap:6px;border:1px solid transparent;border-radius:8px;padding:7px 9px;background:#f5f7fa;color:var(--ink);font-size:11px;font-weight:600;cursor:pointer;text-align:left}.monitor-issue:hover{border-color:#b8c8da}.monitor-issue.warn{background:#fff7e7;color:#9b6100}.monitor-issue.error{background:#ffefef;color:#b82c34}.monitor-issue.stale{background:#f0f3f7;color:#5c6c80}.monitor-overview-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(215px,1fr));gap:10px}.monitor-overview-group{border:1px solid #e6ebf1;border-radius:10px;padding:10px;background:#fbfcfe}.monitor-overview-group.has-issues{border-color:#f0c2c5;background:#fffafa}.monitor-overview-group-head{display:flex;align-items:center;gap:7px;margin-bottom:8px;font-size:12px;font-weight:750}.monitor-overview-group-head small{margin-left:auto;color:var(--muted);font-weight:500}.monitor-node-list{display:grid;gap:6px}.monitor-node{display:flex;align-items:center;gap:7px;width:100%;border:1px solid #e7ecf2;border-radius:7px;background:#fff;padding:7px 8px;color:var(--ink);font-size:11px;font-weight:600;cursor:pointer;text-align:left}.monitor-node:hover{border-color:#91a9c2;box-shadow:0 2px 7px #24375214}.monitor-node .node-status{width:8px;height:8px;border-radius:50%;flex:0 0 auto}.monitor-node .node-name{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.monitor-node .node-level{margin-left:auto;font-size:10px}.monitor-node.ok .node-status{background:#18b979}.monitor-node.warn .node-status{background:#f5a524}.monitor-node.error .node-status{background:#ed5660}.monitor-node.stale .node-status{background:#8996a8}.monitor-node.warn .node-level{color:#a86700}.monitor-node.error .node-level{color:#c63131}.monitor-node.stale .node-level{color:#627084}
    .monitor-groups{display:grid;grid-template-columns:repeat(auto-fit,minmax(330px,1fr));gap:12px;align-items:start}
    .monitor-group{border:1px solid var(--line);border-radius:12px;background:#fff;overflow:hidden;box-shadow:0 3px 14px #2437520d}.monitor-group summary{cursor:pointer;list-style:none;padding:12px 14px;display:flex;align-items:center;gap:9px;font-weight:750}.monitor-group summary::-webkit-details-marker{display:none}.monitor-group summary:before{content:'›';font-size:20px;color:var(--muted);line-height:12px}.monitor-group[open] summary:before{transform:rotate(90deg)}.monitor-group summary .group-count{margin-left:auto;color:var(--muted);font-size:11px;font-weight:500}.monitor-list{border-top:1px solid #edf1f5}.monitor-item{padding:11px 14px;border-bottom:1px solid #edf1f5}.monitor-item:last-child{border-bottom:0}.monitor-item-head{display:flex;align-items:center;gap:8px;font-size:13px}.monitor-item-head strong{font-weight:700;word-break:break-word}.monitor-status{width:8px;height:8px;border-radius:50%;flex:0 0 auto}.monitor-status.ok{background:#18b979}.monitor-status.warn{background:#f5a524}.monitor-status.error{background:#ed5660}.monitor-status.stale{background:#8996a8}.monitor-message{margin:5px 0 0 16px;color:var(--muted);font-size:12px;line-height:1.4}.monitor-age{margin-left:8px;color:#8b98a9;font-size:11px}.monitor-values{display:flex;gap:5px 12px;flex-wrap:wrap;margin:7px 0 0 16px;color:#65758a;font:11px ui-monospace,monospace}.monitor-value b{color:#344862;font-weight:650}.monitor-history{border:1px solid var(--line);border-radius:12px;background:#fff;overflow:hidden}.monitor-history h2{margin:0;padding:13px 15px;border-bottom:1px solid #edf1f5;font-size:14px}.monitor-history-list{max-height:230px;overflow:auto}.monitor-history-row{display:grid;grid-template-columns:92px 1fr 70px;gap:9px;padding:8px 15px;border-bottom:1px solid #edf1f5;font-size:11px}.monitor-history-row:last-child{border-bottom:0}.monitor-history-row time{color:var(--muted)}.monitor-history-row b{word-break:break-word}.monitor-history-row span{font-weight:700;text-align:right}.monitor-history-empty{padding:18px 15px;color:var(--muted);font-size:12px}
    .monitor-checks{margin:9px 0 0 16px;border-top:1px solid #edf1f5}.monitor-check{padding:8px 0;border-bottom:1px solid #edf1f5}.monitor-check:last-child{border-bottom:0}.monitor-check-head{display:flex;align-items:center;gap:7px;font-size:11px}.monitor-check-head strong{font-weight:700}.monitor-check-head .monitor-overall{margin-left:auto;padding:3px 7px}.monitor-check-message{margin:4px 0 0 15px;color:var(--muted);font-size:11px;line-height:1.4}.monitor-check-values{display:flex;gap:5px 12px;flex-wrap:wrap;margin:5px 0 0 15px;color:#65758a;font:10px ui-monospace,monospace}.monitor-check-values .monitor-value b{color:#344862;font-weight:650}.monitor-history{border:1px solid var(--line);border-radius:12px;background:#fff;overflow:hidden}.monitor-history h2{margin:0;padding:13px 15px;border-bottom:1px solid #edf1f5;font-size:14px}.monitor-history-list{max-height:230px;overflow:auto}.monitor-history-row{display:grid;grid-template-columns:92px 1fr 70px;gap:9px;padding:8px 15px;border-bottom:1px solid #edf1f5;font-size:11px}.monitor-history-row:last-child{border-bottom:0}.monitor-history-row time{color:var(--muted)}.monitor-history-row b{word-break:break-word}.monitor-history-row span{font-weight:700;text-align:right}.monitor-history-empty{padding:18px 15px;color:var(--muted);font-size:12px}
    @media(max-width:600px){#monitorPage{inset:56px 0 0;padding:12px 9px}.monitor-summary{padding:14px}.monitor-counts{margin-left:0;width:100%}.monitor-overview{padding:12px}.monitor-overview-grid{grid-template-columns:1fr}.monitor-issue-summary{margin-left:0}.monitor-groups{grid-template-columns:1fr}.monitor-history-row{grid-template-columns:70px 1fr 54px;padding:8px 10px}}
  `;
  document.head.appendChild(style);

  const monitorButton = document.createElement('button');
  monitorButton.id = 'modeMonitor';
  monitorButton.innerHTML = '<svg class="ic"><use href="#target"/></svg>监控';
  document.querySelector('.mode').appendChild(monitorButton);

  const homeMonitorButton = document.createElement('button');
  homeMonitorButton.className = 'home-entry';
  homeMonitorButton.id = 'homeMonitor';
  homeMonitorButton.innerHTML = '<span class="hi" style="background:linear-gradient(135deg,#0f9f9a,#33c7bc)"><svg class="ic"><use href="#target"/></svg></span><span class="hx"><b>监控</b><small>整车状态、设备和系统诊断</small></span><span class="hm"><em id="homeMonitorValue">过期</em><span>总体状态</span></span><svg class="ic chev" viewBox="0 0 24 24"><path d="m9 5 7 7-7 7"/></svg>';
  document.querySelector('#homeRight').appendChild(homeMonitorButton);

  const page = document.createElement('section');
  page.id = 'monitorPage';
  page.innerHTML = '<div class="monitor-shell"><section class="monitor-summary"><h1>小车状态监控</h1><span id="monitorOverall" class="monitor-overall stale">过期</span><div class="monitor-counts"><span>正常 <b id="monitorOk">0</b></span><span>警告 <b id="monitorWarn">0</b></span><span>错误 <b id="monitorError">0</b></span><span>过期 <b id="monitorStale">0</b></span></div></section><section class="monitor-overview"><div class="monitor-overview-head"><h2>节点总览图</h2><span id="monitorIssueSummary" class="monitor-issue-summary"></span></div><div id="monitorIssues" class="monitor-issues"></div><div id="monitorOverviewGrid" class="monitor-overview-grid"></div></section><div id="monitorGroups" class="monitor-groups"></div><section class="monitor-history"><h2>最近状态变化</h2><div id="monitorHistory" class="monitor-history-list"><div class="monitor-history-empty">暂无状态变化</div></div></section></div>';
  document.body.appendChild(page);

  const groupNames = {base: '底盘', arm: '机械臂', weight: '称重', navigation: '导航', task: '任务', graph: 'ROS 图', system: '系统', monitor: '监控'};
  const levelCodes = {0: 'OK', 1: 'WARN', 2: 'ERROR', 3: 'STALE'};
  const levelLabels = {OK: '正常', WARN: '警告', ERROR: '错误', STALE: '过期', UNKNOWN: '未知'};
  const levelCode = level => levelCodes[Number(level)] || 'STALE';
  const levelClass = level => levelCode(level).toLowerCase();
  const levelLabel = (level, text) => levelLabels[String(text || levelCode(level)).toUpperCase()] || '未知';
  window.monitorStatusLabel = value => levelLabels[String(value || 'STALE').toUpperCase()] || '未知';
  const levelPriority = level => ({2: 4, 3: 3, 1: 2, 0: 1}[Number(level)] || 0);
  let history = [];
  let lastItems = new Map();
  let lastSocket = null;
  let monitorGroupsRendered = false;
  const monitorOpenGroups = new Set();

  function rememberMonitorGroupState() {
    if (!monitorGroupsRendered) return;
    document.querySelectorAll('#monitorGroups details[data-monitor-group]').forEach(group => {
      const name = group.dataset.monitorGroup;
      if (!name) return;
      if (group.open) monitorOpenGroups.add(name);
      else monitorOpenGroups.delete(name);
    });
  }

  function renderHistory() {
    const box = $('monitorHistory');
    if (!history.length) {
      box.innerHTML = '<div class="monitor-history-empty">暂无状态变化</div>';
      return;
    }
    box.innerHTML = history.map(item => `<div class="monitor-history-row"><time>${item.time}</time><b>${htmlText(item.name)}<br><small>${htmlText(item.message || '')}</small></b><span class="${item.cls}">${htmlText(item.level)}</span></div>`).join('');
  }

  function resetHistory() {
    history = [];
    lastItems = new Map();
    renderHistory();
  }

  function focusMonitorItem(targetId) {
    const target = document.getElementById(targetId);
    if (!target) return;
    const group = target.closest('details');
    if (group) group.open = true;
    target.scrollIntoView({behavior: 'smooth', block: 'center'});
    target.animate([{backgroundColor: '#fff4d8'}, {backgroundColor: '#fff'}], {duration: 900});
  }

  function renderMonitorPage() {
    rememberMonitorGroupState();
    const diagnostics = state.diagnostics || {};
    const cleanName = item => {
      const raw = String(item.name || 'monitor/unknown');
      const separator = raw.indexOf(': ');
      return separator >= 0 ? raw.slice(separator + 2) : raw;
    };
    const items = Array.isArray(diagnostics.items) ? diagnostics.items : [];
    const counts = items.reduce((result, item) => {
      const key = levelClass(item.level).toLowerCase();
      result[key] = (result[key] || 0) + 1;
      return result;
    }, {ok: 0, warn: 0, error: 0, stale: 0});
    const highestLevel = items.reduce(
      (level, item) => levelPriority(item.level) > levelPriority(level) ? Number(item.level) : level, 0);
    const overall = items.length ? levelCode(highestLevel) : 'STALE';
    if ($('homeMonitorValue')) $('homeMonitorValue').textContent = levelLabels[overall];
    const overallElement = $('monitorOverall');
    overallElement.textContent = levelLabels[overall];
    overallElement.className = `monitor-overall ${overall.toLowerCase()}`;
    $('monitorOk').textContent = counts.ok || 0;
    $('monitorWarn').textContent = counts.warn || 0;
    $('monitorError').textContent = counts.error || 0;
    $('monitorStale').textContent = counts.stale || 0;

    const now = new Date();
    for (const item of items) {
      const displayName = cleanName(item);
      const key = `${item.hardware_id || 'picker_robot'}|${displayName}`;
      const signature = `${item.level}|${item.message || ''}`;
      if (lastItems.has(key) && lastItems.get(key) !== signature) {
        history.unshift({
          time: now.toLocaleTimeString('zh-CN', {hour12: false}),
          name: displayName,
          level: levelLabel(item.level, item.level_text),
          cls: levelClass(item.level),
          message: item.message || ''
        });
        if (history.length > 200) history.length = 200;
      }
      lastItems.set(key, signature);
    }

    const preparedItems = items.map((item, index) => ({...item, _targetId: `monitor-detail-${index}`}));
    const checkKind = item => {
      const name = cleanName(item);
      const match = name.match(/^(.*)\/(driver|serial)$/i);
      return match ? {deviceName: match[1], kind: match[2].toLowerCase()} : {deviceName: name, kind: ''};
    };
    const deviceMap = new Map();
    for (const item of preparedItems) {
      const {deviceName, kind} = checkKind(item);
      const key = `${item.hardware_id || 'picker_robot'}|${deviceName}`;
      let device = deviceMap.get(key);
      if (!device) {
        device = {name: deviceName, checks: [], hardware_id: item.hardware_id || 'picker_robot'};
        deviceMap.set(key, device);
      }
      device.checks.push({...item, _checkKind: kind});
    }
    const deviceItems = Array.from(deviceMap.values()).map((device, index) => {
      const checks = device.checks.slice().sort((a, b) => {
        const rank = {driver: 0, serial: 1};
        return (rank[a._checkKind] ?? 2) - (rank[b._checkKind] ?? 2);
      });
      const worst = checks.reduce((result, item) =>
        levelPriority(item.level) > levelPriority(result.level) ? item : result, checks[0]);
      return {
        ...device,
        checks,
        level: worst?.level ?? 3,
        level_text: levelLabel(worst?.level, worst?.level_text),
        message: worst?.message || '',
        _targetId: `monitor-device-${index}`
      };
    });
    const groups = {};
    for (const item of deviceItems) {
      const group = cleanName(item).split('/')[0] || 'monitor';
      (groups[group] ??= []).push(item);
    }
    const order = ['base', 'arm', 'weight', 'navigation', 'task', 'graph', 'system', 'monitor'];
    const entries = Object.entries(groups).sort((a, b) => {
      const ai = order.indexOf(a[0]);
      const bi = order.indexOf(b[0]);
      return (ai < 0 ? 99 : ai) - (bi < 0 ? 99 : bi);
    });
    const issueItems = deviceItems.filter(item => Number(item.level) > 0).sort((a, b) => levelPriority(b.level) - levelPriority(a.level) || cleanName(a).localeCompare(cleanName(b)));
    $('monitorIssueSummary').innerHTML = issueItems.length ? `异常节点 <b>${issueItems.length}</b> 项` : '全部节点正常';
    $('monitorIssues').innerHTML = issueItems.map(item => {
      const cls = levelClass(item.level);
      return `<button type="button" class="monitor-issue ${cls}" data-monitor-target="${item._targetId}"><i class="monitor-status ${cls}"></i><span>${htmlText(cleanName(item))}</span><b>${htmlText(levelLabel(item.level, item.level_text))}</b></button>`;
    }).join('');
    const overviewEntries = entries.map(([group, groupItems]) => [group, [...groupItems].sort((a, b) => levelPriority(b.level) - levelPriority(a.level) || cleanName(a).localeCompare(cleanName(b)))]);
    $('monitorOverviewGrid').innerHTML = overviewEntries.map(([group, groupItems]) => {
      const bad = groupItems.some(item => Number(item.level) > 0);
      const nodes = groupItems.map(item => {
        const cls = levelClass(item.level);
        return `<button type="button" class="monitor-node ${cls}" data-monitor-target="${item._targetId}"><i class="node-status"></i><span class="node-name">${htmlText(cleanName(item))}</span><span class="node-level">${htmlText(levelLabel(item.level, item.level_text))}</span></button>`;
      }).join('');
      return `<section class="monitor-overview-group ${bad ? 'has-issues' : ''}"><div class="monitor-overview-group-head"><span>${htmlText(groupNames[group] || group)}</span><small>${groupItems.length} 项</small></div><div class="monitor-node-list">${nodes}</div></section>`;
    }).join('') || '<div class="monitor-history-empty">等待监控诊断数据</div>';
    $('monitorGroups').innerHTML = entries.map(([group, groupItems]) => {
      groupItems.sort((a, b) => levelPriority(b.level) - levelPriority(a.level) || String(a.name).localeCompare(String(b.name)));
      const bad = groupItems.some(item => Number(item.level) > 0);
      const body = groupItems.map(item => {
        const cls = levelClass(item.level);
        const checks = item.checks.map(check => {
          const checkCls = levelClass(check.level);
          const checkName = check._checkKind === 'driver' ? '驱动' : check._checkKind === 'serial' ? '串口' : cleanName(check);
          const age = Number(check.age_sec);
          const ageText = Number.isFinite(age) ? `更新于 ${Math.max(0, age).toFixed(1)} 秒前` : '更新时间未知';
          const values = (check.values || []).map(value => `<span class="monitor-value">${htmlText(value.key)}=<b>${htmlText(value.value)}</b></span>`).join('');
          return `<div class="monitor-check"><div class="monitor-check-head"><i class="monitor-status ${checkCls}"></i><strong>${htmlText(checkName)}</strong><span class="monitor-overall ${checkCls}">${htmlText(levelLabel(check.level, check.level_text))}</span></div><div class="monitor-check-message">${htmlText(check.message || '')}<span class="monitor-age">${ageText}</span></div>${values ? `<div class="monitor-check-values">${values}</div>` : ''}</div>`;
        }).join('');
        return `<article id="${item._targetId}" class="monitor-item"><div class="monitor-item-head"><i class="monitor-status ${cls}"></i><strong>${htmlText(cleanName(item))}</strong><span class="monitor-overall ${cls}" style="margin-left:auto;padding:3px 7px">${htmlText(levelLabel(item.level, item.level_text))}</span></div><div class="monitor-checks">${checks}</div></article>`;
      }).join('');
      const open = monitorGroupsRendered ? monitorOpenGroups.has(group) : bad;
      return `<details class="monitor-group" data-monitor-group="${htmlText(group)}" ${open ? 'open' : ''}><summary><span>${htmlText(groupNames[group] || group)}</span><span class="group-count">${groupItems.length} 项</span></summary><div class="monitor-list">${body}</div></details>`;
    }).join('') || '<div class="monitor-history-empty">等待监控诊断数据</div>';
    if (entries.length) monitorGroupsRendered = true;
    document.querySelectorAll('#monitorGroups details[data-monitor-group]').forEach(group => {
      group.addEventListener('toggle', () => {
        const name = group.dataset.monitorGroup;
        if (!name) return;
        if (group.open) monitorOpenGroups.add(name);
        else monitorOpenGroups.delete(name);
      });
    });
    document.querySelectorAll('[data-monitor-target]').forEach(button => {
      button.onclick = () => focusMonitorItem(button.dataset.monitorTarget);
    });
    renderHistory();
  }

  window.renderMonitorPage = renderMonitorPage;
  monitorButton.onclick = () => {
    mode = 'monitor';
    document.body.classList.add('monitor-page-active');
    document.body.classList.remove('home-active', 'home-hidden', 'task-page', 'route-editing', 'route-navigation', 'mapping-active');
    $('home').classList.add('home-hidden');
    $('taskPanel')?.classList.remove('open');
    $('routeDrawer')?.classList.remove('open');
    document.querySelectorAll('.mode button').forEach(button => button.classList.remove('on'));
    monitorButton.classList.add('on');
    renderMonitorPage();
  };
  homeMonitorButton.onclick = () => monitorButton.click();
  const leaveMonitor = () => {
    document.body.classList.remove('monitor-page-active');
    monitorButton.classList.remove('on');
  };
  ['modeNav', 'modeMap', 'modeRoute', 'modeTask', 'brandHome', 'homeReturn'].forEach(id => $(id)?.addEventListener('click', leaveMonitor));
  setInterval(() => {
    if (ws !== lastSocket) {
      if (lastSocket) resetHistory();
      lastSocket = ws;
    }
    if (mode === 'monitor') renderMonitorPage();
  }, 500);
})();
