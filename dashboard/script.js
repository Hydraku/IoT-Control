const PHASES = [
  { label: 'Etching',    dur: 20 },
  { label: 'Delay',      dur: 20 },
  { label: 'Travelator', dur: 20 },
];

let state = 'idle', phaseIdx = -1, countdown = 0, ticker = null;
let m1Running = false, m2Running = false, hwLinked = false;
let deviceIP = '';

// ── Page switching ───────────────────────────────────────────────────────────
function showPage(id) {
  document.querySelectorAll('.page').forEach(p => p.classList.remove('active'));
  document.getElementById(id).classList.add('active');
}

function doLogout() {
  deviceIP = '';
  hwLinked = false;
  state = 'idle'; phaseIdx = -1;
  if (ticker) { clearInterval(ticker); ticker = null; }
  document.getElementById('login-ip').value = '';
  document.getElementById('login-err').classList.remove('show');
  document.getElementById('login-btn').innerHTML = '<i class="bi bi-key-fill"></i> &nbsp; Login';
  document.getElementById('login-btn').disabled = false;
  showPage('page-login');
  setTimeout(() => document.getElementById('login-ip').focus(), 100);
}

// ── Clock ────────────────────────────────────────────────────────────────────
function updateClock() {
  const el = document.getElementById('clock');
  if (el) el.textContent = new Date().toLocaleTimeString('en-GB', { hour12: false });
}
setInterval(updateClock, 1000); updateClock();

// ── Log ──────────────────────────────────────────────────────────────────────
function addLog(msg, cls = '') {
  const box = document.getElementById('log');
  if (!box) return;
  const t   = new Date().toLocaleTimeString('en-GB', { hour12: false });
  const row = document.createElement('div');
  row.className = 'log-line';
  row.innerHTML = `<span class="log-ts">${t}</span><span class="log-msg ${cls}">${msg}</span>`;
  box.appendChild(row);
  box.scrollTop = box.scrollHeight;
}

// ── Login ────────────────────────────────────────────────────────────────────
async function doLogin() {
  const ip  = document.getElementById('login-ip').value.trim();
  const btn = document.getElementById('login-btn');
  const err = document.getElementById('login-err');

  if (!ip) {
    err.textContent = 'Please enter an IP address.';
    err.classList.add('show'); return;
  }
  err.classList.remove('show');
  btn.disabled = true;
  btn.innerHTML = '<i class="bi bi-hourglass-split"></i> &nbsp; Connecting…';

  try {
    const r = await fetch('http://' + ip + '/status', { signal: AbortSignal.timeout(3000) });
    const j = await r.json();
    if (j.status === 'ok') {
      deviceIP = ip;
      document.getElementById('conn-ip').textContent = ip;
      showPage('page-dash');
      setHwLinked(true);
      addLog('Connected to hardware at ' + ip, 'success');
      addLog('Dashboard ready.', '');
    } else {
      err.textContent = 'Device responded but returned an unexpected status.';
      err.classList.add('show');
    }
  } catch(e) {
    err.textContent = 'Could not reach device — check IP address and WiFi.';
    err.classList.add('show');
  }

  btn.disabled = false;
  btn.innerHTML = '<i class="bi bi-key-fill"></i> &nbsp; Login';
}

// ── Hardware helpers ─────────────────────────────────────────────────────────
function setHwLinked(ok) {
  hwLinked = ok;
  const isRunning = state === 'running';
  document.getElementById('btn-main').disabled  = !ok || isRunning || state === 'done';
  document.getElementById('btn-reset').disabled = !ok;
  document.getElementById('locked-notice').style.display = ok ? 'none' : 'block';
}

async function hwCall(endpoint, logLabel) {
  if (!deviceIP) return false;
  try {
    await fetch('http://' + deviceIP + endpoint, { signal: AbortSignal.timeout(4000) });
    addLog(logLabel + ' — OK', 'success');
    return true;
  } catch(e) {
    addLog(logLabel + ' — Failed (' + e.message + ')', 'error');
    return false;
  }
}

// ── Status helpers ───────────────────────────────────────────────────────────
function setMotor1(on) {
  m1Running = on;
  document.getElementById('m-m1').textContent = on ? 'ON' : 'OFF';
  document.getElementById('mc-m1').className  = 'stat-card' + (on ? ' on' : '');
}
function setMotor2(on) {
  m2Running = on;
  document.getElementById('m-m2').textContent = on ? 'ON' : 'OFF';
  document.getElementById('mc-m2').className  = 'stat-card' + (on ? ' on' : '');
}

function updateTimeline(pIdx, secs) {
  for (let i = 0; i < 3; i++) {
    document.getElementById('sp' + i).className =
      'phase-box' + (i === pIdx ? ' active' : i < pIdx ? ' done' : '');
  }
  const elapsed = (pIdx >= 0 ? pIdx * 20 : 0) + (20 - secs);
  const pct     = Math.min(100, Math.round(elapsed / 60 * 100));
  document.getElementById('seq-fill').style.width = pct + '%';
  document.getElementById('seq-pct').textContent  = (pIdx >= 0 ? Math.min(elapsed, 60) : 0) + ' / 60s';
  document.getElementById('m-phase').textContent  = pIdx >= 0 ? PHASES[pIdx].label : 'Idle';
  document.getElementById('m-timer').textContent  = secs >= 0 ? secs + 's' : '--';

  const mc = document.getElementById('mc-timer');
  if      (secs > 0 && secs <= 5) mc.className = 'stat-card warn';
  else if (pIdx >= 0)              mc.className = 'stat-card active';
  else                             mc.className = 'stat-card';
}

// ── Sequence engine ──────────────────────────────────────────────────────────
function stopTicker() { if (ticker) { clearInterval(ticker); ticker = null; } }

function startPhase(idx) {
  phaseIdx  = idx;
  countdown = PHASES[idx].dur;
  updateTimeline(idx, countdown);

  if (idx === 0) { setMotor1(true);  setMotor2(false); addLog('Etching unit turned ON', 'success'); }
  if (idx === 1) { setMotor1(false); setMotor2(false); addLog('Etching done — waiting before travel', 'warn'); }
  if (idx === 2) { setMotor1(false); setMotor2(true);  addLog('Travelator started', 'info'); }

  stopTicker();
  ticker = setInterval(() => {
    countdown--;
    updateTimeline(phaseIdx, countdown);
    if (countdown <= 0) { stopTicker(); phaseEnd(idx); }
  }, 1000);
}

function phaseEnd(idx) {
  if (idx === 0) {
    setMotor1(false); addLog('Etching complete!', 'success'); startPhase(1);
  } else if (idx === 1) {
    addLog('Delay done — starting travelator', 'success'); startPhase(2);
  } else {
    setMotor2(false);
    addLog('Travelator stopped.', 'info');
    addLog('<i class="bi bi-check-circle-fill"></i> Sequence complete!', 'success');
    state = 'done';
    for (let i = 0; i < 3; i++) document.getElementById('sp' + i).className = 'phase-box done';
    document.getElementById('seq-fill').style.width = '100%';
    document.getElementById('seq-pct').textContent  = '60 / 60s';
    document.getElementById('m-phase').textContent  = 'Done';
    document.getElementById('m-timer').textContent  = '--';
    document.getElementById('mc-timer').className   = 'stat-card done';
    document.getElementById('mc-phase').className   = 'stat-card done';
    document.getElementById('btn-main').disabled    = true;
  }
}

async function handleMain() {
  if (!hwLinked || state !== 'idle') return;
  const btn = document.getElementById('btn-main');
  btn.disabled = true;
  btn.innerHTML = '<i class="bi bi-hourglass-split"></i> &nbsp; Sending…';
  addLog('Sending start command…', 'info');

  const ok = await hwCall('/start', 'Start command');
  if (!ok) {
    addLog('Failed to start — check connection.', 'error');
    setHwLinked(false);
    btn.innerHTML = '<i class="bi bi-play-fill"></i> Start Sequence';
    btn.disabled = false;
    return;
  }

  state = 'running';
  btn.innerHTML = '<i class="bi bi-stop-fill"></i> &nbsp; Running…';
  btn.classList.add('running');
  addLog('Sequence started!', 'success');
  startPhase(0);
}

async function handleReset() {
  if (!hwLinked) return;
  stopTicker();
  state = 'idle'; phaseIdx = -1;
  setMotor1(false); setMotor2(false);
  updateTimeline(-1, -1);
  for (let i = 0; i < 3; i++) document.getElementById('sp' + i).className = 'phase-box';
  document.getElementById('seq-fill').style.width = '0%';
  document.getElementById('seq-pct').textContent  = '0 / 60s';
  document.getElementById('m-phase').textContent  = 'Idle';
  document.getElementById('m-timer').textContent  = '--';
  document.getElementById('mc-timer').className   = 'stat-card';
  document.getElementById('mc-phase').className   = 'stat-card';
  addLog('System reset.', 'warn');
  const btn = document.getElementById('btn-main');
  btn.innerHTML = '<i class="bi bi-play-fill"></i> Start Sequence';
  btn.classList.remove('running');
  btn.disabled = false;
  addLog('Sending reset command…', 'info');
  await hwCall('/reset', 'Reset command');
}

// Focus IP on load
window.addEventListener('load', () => document.getElementById('login-ip').focus());