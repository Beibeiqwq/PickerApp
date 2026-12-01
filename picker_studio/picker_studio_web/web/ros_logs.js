(() => {
  const style = document.createElement('style');
  style.textContent = [
    'body.ros-logs-page #home,body.ros-logs-page #workspace{display:none}',
    'body.ros-logs-page #rosLogPanel{display:flex}',
    '.ros-log-panel{position:fixed;z-index:20;inset:62px 0 0;display:none;flex-direction:column;padding:18px 20px;background:var(--bg);overflow:hidden}',
    '.ros-log-head{display:flex;align-items:center;gap:12px;flex-wrap:wrap}.ros-log-head h1{margin:0;font-size:20px}.ros-log-count{color:var(--muted);font-size:12px}',
    '.ros-log-toolbar{display:flex;align-items:center;gap:8px;flex-wrap:wrap;margin-top:14px;padding:10px;border:1px solid var(--line);border-radius:10px;background:var(--panel)}',
    '.ros-log-toolbar select,.ros-log-toolbar input{height:34px;padding:0 9px;border:1px solid var(--line);border-radius:7px;background:var(--panel);color:var(--ink)}.ros-log-toolbar input{min-width:180px;flex:1}',
    '.ros-log-toolbar label{display:flex;align-items:center;gap:4px;color:var(--muted);font-size:12px;white-space:nowrap}.ros-log-toolbar button{height:34px;padding:0 10px;border-radius:7px;background:var(--panel2);font-weight:600}.ros-log-toolbar button.on{color:var(--blue);background:#eef5ff}',
    '.ros-log-levels{display:flex;align-items:center;gap:7px;flex-wrap:wrap}.ros-log-list{flex:1;min-height:0;margin-top:12px;overflow:auto;border:1px solid var(--line);border-radius:10px;background:var(--panel);font:12px/1.5 ui-monospace,SFMono-Regular,monospace}',
    '.ros-log-row{display:grid;grid-template-columns:190px 70px minmax(160px,250px) 1fr;gap:10px;padding:8px 10px;border-bottom:1px solid #edf1f5}.ros-log-row:last-child{border-bottom:0}',
    '.ros-log-row .ros-time,.ros-log-row .ros-source,.ros-log-row .ros-location{color:var(--muted);overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.ros-log-row .ros-message{white-space:pre-wrap;overflow-wrap:anywhere}',
    '.ros-level{font-weight:700}.ros-level.DEBUG{color:#64748b}.ros-level.INFO{color:#16805b}.ros-level.WARN{color:#b77900}.ros-level.ERROR,.ros-level.FATAL{color:var(--red)}.ros-log-notice{margin-top:8px;color:var(--red);font-size:12px}',
    '#homeRight{grid-template-rows:repeat(6,minmax(0,1fr))}@media(max-width:760px){#homeRight{grid-template-rows:repeat(6,105px)}}',
    '@media(max-width:800px){.ros-log-panel{inset:56px 0 0;padding:12px 9px}.ros-log-row{grid-template-columns:125px 58px 1fr;gap:6px}.ros-log-row .ros-location{grid-column:1/-1}.ros-log-toolbar input{min-width:120px}}'
  ].join('');
  document.head.appendChild(style);

  const homeLogButton = document.createElement('button');
  homeLogButton.id = 'homeRosLogs';
  homeLogButton.className = 'home-entry';
  homeLogButton.innerHTML = '<span class="hi" style="background:linear-gradient(135deg,#148f91,#36b6a0)"><svg class="ic"><use href="#serialize"/></svg></span><span class="hx"><b>ROS 日志</b><small>查看全部节点日志并按条件筛选</small></span><span class="hm"><em>实时</em><span>日志流</span></span><svg class="ic chev" viewBox="0 0 24 24"><path d="m9 5 7 7-7 7"/></svg>';
  $('homeRight').appendChild(homeLogButton);

  const logButton = document.createElement('button');
  logButton.id = 'modeRosLogs';
  logButton.className = 'mode-button';
  logButton.textContent = '▤ 日志';
  document.querySelector('.mode').appendChild(logButton);

  const panel = document.createElement('main');
  panel.id = 'rosLogPanel';
  panel.className = 'ros-log-panel';
  panel.innerHTML = [
    '<div class="ros-log-head"><h1>ROS 日志</h1><span class="ros-log-count" id="rosLogCount">未收到日志</span></div>',
    '<div class="ros-log-toolbar">',
    '<select id="rosLoggerFilter"><option value="">全部节点 / Logger</option></select>',
    '<label><input id="rosLoggerPrefix" type="checkbox">前缀匹配</label>',
    '<input id="rosLogKeyword" placeholder="搜索日志内容或 Logger">',
    '<select id="rosLogLevel"><option value="">全部级别</option>',
    '<option value="10">DEBUG</option><option value="20">INFO</option>',
    '<option value="30">WARN</option><option value="40">ERROR</option>',
    '<option value="50">FATAL</option></select>',
    '<button id="rosLogPause">暂停滚动</button><button id="rosLogClear">清空显示</button></div>',
    '<div class="ros-log-notice" id="rosLogNotice"></div><div class="ros-log-list" id="rosLogList"></div>'
  ].join('');
  document.body.appendChild(panel);

  let rosLogs = [];
  let rosLastSequence = 0;
  let rosPaused = false;
  let rosRenderTimer = null;

  const escapeHtml = value => String(value == null ? '' : value).replace(/[&<>"']/g, character => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
  }[character]));
  const matches = entry => {
    const logger = $('rosLoggerFilter').value;
    const keyword = $('rosLogKeyword').value.trim().toLowerCase();
    const level = Number($('rosLogLevel').value);
    const source = String(entry.logger || '');
    const prefixMatch = source === logger || source.startsWith(`${logger}/`);
    if (logger && ($('rosLoggerPrefix').checked ? !prefixMatch : source !== logger)) return false;
    if (level && +entry.level_value !== level) return false;
    return !keyword || `${entry.logger || ''} ${entry.message || ''}`.toLowerCase().includes(keyword);
  };
  const visibleLogs = () => rosLogs.filter(matches).slice(-500);
  const renderSources = () => {
    const select = $('rosLoggerFilter');
    const current = select.value;
    const sources = [...new Set(rosLogs.map(entry => entry.logger).filter(Boolean))].sort();
    select.innerHTML = '<option value="">全部节点 / Logger</option>' + sources.map(source =>
      `<option value="${escapeHtml(source)}">${escapeHtml(source)}</option>`).join('');
    if (sources.includes(current)) select.value = current;
  };
  const renderLogs = () => {
    rosRenderTimer = null;
    const list = $('rosLogList');
    renderSources();
    const entries = visibleLogs();
    list.innerHTML = entries.length ? entries.map(entry => {
      const location = entry.file ? `<small class="ros-location">  ${escapeHtml(entry.file)}:${Number(entry.line) || 0}</small>` : '';
      return `<div class="ros-log-row"><span class="ros-time">${escapeHtml(entry.stamp || '--')}</span><span class="ros-level ${escapeHtml(entry.level || 'UNKNOWN')}">${escapeHtml(entry.level || 'UNKNOWN')}</span><span class="ros-source" title="${escapeHtml(entry.logger)}">${escapeHtml(entry.logger || '--')}</span><span class="ros-message">${escapeHtml(entry.message || '')}${location}</span></div>`;
    }).join('') : '<div style="padding:18px;color:var(--muted)">当前筛选条件没有日志</div>';
    $('rosLogCount').textContent = `缓存 ${rosLogs.length} 条 · 显示 ${entries.length} 条 · 最新序号 ${rosLastSequence}`;
    if (!rosPaused) list.scrollTop = list.scrollHeight;
  };
  const scheduleRender = () => {
    if (rosRenderTimer === null) rosRenderTimer = setTimeout(renderLogs, 50);
  };

  const handleRosLogs = message => {
    if (message.reset) {
      rosLogs = [];
      rosLastSequence = 0;
      $('rosLogNotice').textContent = message.dropped_count ?
        `缓存已覆盖，丢弃 ${message.dropped_count} 条旧日志` : '';
    }
    for (const entry of message.entries || []) {
      const sequence = Number(entry.sequence) || 0;
      if (sequence <= rosLastSequence) continue;
      rosLogs.push(entry);
      rosLastSequence = sequence;
    }
    if (rosLogs.length > 2000) rosLogs = rosLogs.slice(-2000);
    scheduleRender();
  };
  window.handleRosLogs = handleRosLogs;

  const resetForConnection = () => {
    rosLogs = [];
    rosLastSequence = 0;
    $('rosLogNotice').textContent = '';
    scheduleRender();
  };

  const enterLogs = () => {
    mode = 'ros_logs';
    document.body.classList.remove('home-active', 'task-page', 'route-editing', 'route-navigation', 'mapping-active');
    $('home').classList.add('home-hidden');
    $('routeDrawer').classList.remove('open');
    if (typeof taskPanel !== 'undefined') taskPanel.classList.remove('open');
    document.body.classList.add('ros-logs-page');
    document.querySelectorAll('.mode button').forEach(button => button.classList.remove('on'));
    logButton.classList.add('on');
    renderLogs();
  };
  const leaveLogs = () => {
    document.body.classList.remove('ros-logs-page');
    logButton.classList.remove('on');
  };
  logButton.onclick = enterLogs;
  homeLogButton.addEventListener('click', enterLogs);
  ['modeNav', 'modeMap', 'modeRoute', 'brandHome', 'homeReturn', 'homeNav', 'homeMap', 'homeMaps', 'homeTasks']
    .forEach(id => $(id)?.addEventListener('click', leaveLogs));
  document.querySelector('.mode').addEventListener('click', event => {
    if (event.target !== logButton && !logButton.contains(event.target)) leaveLogs();
  });
  $('rosLoggerFilter').onchange = renderLogs;
  $('rosLoggerPrefix').onchange = renderLogs;
  $('rosLogKeyword').oninput = renderLogs;
  $('rosLogLevel').onchange = renderLogs;
  $('rosLogPause').onclick = () => {
    rosPaused = !rosPaused;
    $('rosLogPause').classList.toggle('on', rosPaused);
    $('rosLogPause').textContent = rosPaused ? '继续滚动' : '暂停滚动';
  };
  $('rosLogClear').onclick = () => {
    rosLogs = [];
    rosLastSequence = 0;
    $('rosLogNotice').textContent = '已清空浏览器日志显示';
    renderLogs();
  };

  const wrapSocket = socket => {
    if (!socket || socket.__rosLogWrapped) return;
    const previous = socket.onmessage;
    socket.onmessage = event => {
      if (typeof event.data === 'string') {
        try {
          const message = JSON.parse(event.data);
          if (message.t === 'ros_logs') {
            handleRosLogs(message);
            return;
          }
          if (message.t === 'auth' && message.ok) resetForConnection();
        } catch (error) {
          // The existing WebSocket handler reports malformed protocol messages.
        }
      }
      if (previous) previous.call(socket, event);
    };
    socket.__rosLogWrapped = true;
  };
  const originalConnect = connect;
  const wrappedConnect = () => {
    originalConnect();
    setTimeout(() => wrapSocket(ws), 0);
  };
  connect = wrappedConnect;
  $('connect').onclick = wrappedConnect;
  wrapSocket(ws);
})();
