'use strict';

const studioAccess = (() => {
  const remote = /^\/studio\/vehicles\/[\w-]+\/(?:index\.html)?$/.test(location.pathname);
  const protocol = location.protocol === 'https:' ? 'wss:' : 'ws:';
  const socketPath = remote ? new URL('ws', location.href).pathname : '/ws';
  const readings = new Set([
    'list_maps', 'load_map_edit', 'mapping_params_get', 'task_config_get',
    'task_config_validate', 'bt_task_status', 'studio_status', 'ping'
  ]);
  let client = '';
  let control = {};
  let online = false;
  let name = '';
  let serial = '';

  function ownsControl() {
    return online && client !== '' && control.owner === client;
  }

  function render() {
    const status = document.getElementById('studioControl');
    const action = document.getElementById('studioControlAction');
    if (!status || !action) return;
    const hasControl = ownsControl();
    const requiresLocalAuthorization = control.local_authorization_required !== false;
    status.textContent = !online ? '控制台未连接' : !remote && !control.available ? '现场控制' :
      hasControl ? (control.motion_enabled ? '远程控制中' : '远程控制中 · 运动未启用') :
      control.owner ? '远程已占用' : remote ? (control.enabled ? '只读 · 可申请控制' : '只读 · 等待现场授权') :
      !requiresLocalAuthorization ? '现场控制 · 管理员可申请远程控制' :
      control.enabled ? '现场控制 · 远程已开放' : '现场控制 · 远程已关闭';
    status.dataset.tone = !online ? 'neutral' : hasControl ? 'active' :
      control.owner ? 'busy' : remote && control.enabled ? 'ready' : 'neutral';
    action.hidden = !remote && (!control.available || !requiresLocalAuthorization);
    action.disabled = !online || (remote && (!control.enabled || (control.owner && !hasControl)));
    action.textContent = remote ? (hasControl ? '交回控制权' : '取得控制权') :
      control.enabled ? '收回远程控制' : '开放远程控制 8 小时';
    const vehicle = document.getElementById('studioVehicle');
    vehicle.textContent = [name, serial].filter(Boolean).join(' · ');
    vehicle.title = vehicle.textContent;
  }

  function init() {
    const action = document.getElementById('studioControlAction');
    action.addEventListener('click', () => {
      const type = remote ? (ownsControl() ? 'studio_release' : 'studio_acquire') :
        control.enabled ? 'studio_disable' : 'studio_enable';
      if (type !== 'studio_enable' || window.confirm('允许 PickerApp 管理员在接下来的 8 小时内申请控制这台车？')) {
        send({ t: type });
      }
    });
    render();
    if (remote) fetch(new URL('context', location.href), { cache: 'no-store' })
      .then((response) => response.ok ? response.json() : {})
      .then((vehicle) => { name = vehicle.name || ''; serial = vehicle.sn || ''; render(); })
      .catch(() => {});
  }

  return {
    remote,
    socketUrl: `${protocol}//${location.host}${socketPath}`,
    init,
    update(message) {
      const hadControl = ownsControl();
      if (message.t === 'auth') { client = message.client || ''; online = message.ok === true; }
      if (message.t === 'state') {
        control = message.studio_control || {};
        if (!remote) {
          name = message.studio_vehicle?.name || '';
          serial = message.studio_vehicle?.sn || '';
        }
      }
      if (remote && hadControl && !ownsControl()) window.dispatchEvent(new Event('studio-control-lost'));
      render();
    },
    offline() {
      client = '';
      control = {};
      online = false;
      window.dispatchEvent(new Event('studio-control-lost'));
      render();
    },
    canSend(type) {
      return !remote || readings.has(type) || type === 'studio_acquire' || type === 'studio_release' || ownsControl();
    }
  };
})();
