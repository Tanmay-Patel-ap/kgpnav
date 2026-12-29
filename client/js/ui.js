const routeResult = document.getElementById('route-result');
const routeDistance = document.getElementById('route-distance');
const routeTime = document.getElementById('route-time');
const stepsList = document.getElementById('steps-list');
const statusText = document.getElementById('status-text');

function showSidebar() {
  if (routeResult) routeResult.classList.remove('hidden');
}

function hideSidebar() {
  if (routeResult) routeResult.classList.add('hidden');
  const oc = document.getElementById('outdoor-content');
  if (oc) oc.classList.remove('search-collapsed');
}

const searchExpandBtn = document.getElementById('search-expand-btn');
if (searchExpandBtn) searchExpandBtn.addEventListener('click', () => {
  const oc = document.getElementById('outdoor-content');
  if (oc) oc.classList.remove('search-collapsed');
});

const clearBtn = document.getElementById('clear-route-btn');
if (clearBtn) clearBtn.addEventListener('click', () => {
  hideSidebar();
  clearRoute();
  ['origin-input', 'dest-input'].forEach(id => {
    const el = document.getElementById(id);
    if (el) el.value = '';
  });
  ['origin-dropdown', 'dest-dropdown'].forEach(id => {
    const el = document.getElementById(id);
    if (el) el.innerHTML = '';
  });
  if (typeof getSearchState === 'function') {
    const ss = getSearchState();
    ss.origin.building = null;
    ss.origin.room = null;
    ss.dest.building = null;
    ss.dest.room = null;
  }
  if (window._roomUpdate) {
    window._roomUpdate.updateRoomWrap('origin', null);
    window._roomUpdate.updateRoomWrap('dest', null);
  }
  setStatus('Ready');
});

function setRouteStats(distance) {
  const m = distance != null ? distance : 0;
  routeDistance.innerHTML = `${(m / 1000).toFixed(2)}<span class="unit"> km</span>`;
  routeTime.innerHTML = `${Math.ceil(m / 80)}<span class="unit"> min</span>`;
}

function updateSidebar(origin, dest, routeData) {
  if (!routeDistance || !routeTime || !stepsList) return;
  setRouteStats(routeData && routeData.distance);
  stepsList.innerHTML = '';
  [
    `Start at <b>${escapeHtml(origin ? origin.name : '?')}</b>`,
    'Follow the highlighted path',
    `Arrive at <b>${escapeHtml(dest ? dest.name : '?')}</b>`
  ].forEach((s, i) => {
    const div = document.createElement('div');
    div.className = 'step-item';
    div.innerHTML = `<span class="step-num">0${i + 1}</span><span>${s}</span>`;
    stepsList.appendChild(div);
  });
}

function updateSidebarCombined(origin, dest, routeData) {
  if (!routeDistance || !routeTime || !stepsList) return;
  setRouteStats(routeData && routeData.distance);

  const steps = routeData.steps || [];
  const exitIdx = steps.findIndex(s => (s.text || '').startsWith('Exit'));
  const enterIdx = steps.findIndex(s => (s.text || '').startsWith('Enter'));
  stepsList.innerHTML = '';

  function renderSection(header, start, end) {
    if (start >= end) return;
    const hdr = document.createElement('div');
    hdr.className = 'section-divider';
    hdr.textContent = header;
    stepsList.appendChild(hdr);
    for (let i = start; i < end; i++) {
      const t = steps[i].text || '';
      let icon = '·';
      if (t.startsWith('Start')) icon = '●';
      else if (t.startsWith('Walk')) icon = '↑';
      else if (t.startsWith('Take') || t.startsWith('Turn')) icon = t.includes('right') ? '→' : '←';
      else if (t.startsWith('Exit')) icon = '◁';
      else if (t.startsWith('Enter')) icon = '▷';
      else if (t.startsWith('Arrive') || /is (ahead|on your)/.test(t)) icon = '★';

      const div = document.createElement('div');
      div.className = 'step-item';
      div.innerHTML = `<span class="step-num">${icon}</span><span>${escapeHtml(t)}</span>`;
      stepsList.appendChild(div);
    }
  }

  const originName = origin ? origin.name : 'building';
  const destName = dest ? dest.name : 'building';

  if (exitIdx === -1 && enterIdx === -1) {
    if (steps.length === 0) {
      const div = document.createElement('div');
      div.className = 'step-item';
      div.innerHTML = `<span class="step-num">★</span><span>Already at ${escapeHtml(originName)}</span>`;
      stepsList.appendChild(div);
    } else if (routeData.outdoor_distance === 0 && (routeData.has_indoor_from || routeData.has_indoor_to)) {
      renderSection('inside ' + originName, 0, steps.length);
    } else {
      renderSection('in campus', 0, steps.length);
    }
    return;
  }

  if (exitIdx > 0) renderSection('inside ' + originName, 0, exitIdx);
  const campusStart = exitIdx >= 0 ? exitIdx + 1 : 0;
  const campusEnd = enterIdx >= 0 ? enterIdx : steps.length;
  if (campusStart < campusEnd) renderSection('in campus', campusStart, campusEnd);
  if (enterIdx >= 0 && enterIdx + 1 < steps.length) renderSection('inside ' + destName, enterIdx + 1, steps.length);
}

function setStatus(msg) {
  if (statusText) statusText.textContent = msg;
}

const routeBtn = document.getElementById('route-btn');
if (routeBtn) routeBtn.addEventListener('click', () => {
  const { origin, dest } = getSearchState();
  if (!origin.building) { setStatus('Select origin'); return; }
  if (!dest.building) { setStatus('Select destination'); return; }
  if (origin.building.id === dest.building.id && !origin.room && !dest.room) {
    setStatus('Same location');
    return;
  }
  fetchAndDrawRoute(origin.building, dest.building, origin.room, dest.room);
});

function toggleTheme() {
  const html = document.documentElement;
  const isDark = html.getAttribute('data-theme') === 'dark';
  const next = isDark ? 'light' : 'dark';
  html.setAttribute('data-theme', next);
  try { localStorage.setItem('theme', next); } catch (_) {}

  const moon = document.getElementById('theme-icon-moon');
  const sun = document.getElementById('theme-icon-sun');
  if (moon) moon.style.display = isDark ? 'none' : 'flex';
  if (sun) sun.style.display = isDark ? 'flex' : 'none';

  if (window.map && window.tileLayer) window.map.removeLayer(window.tileLayer);
  window.tileLayer = L.tileLayer(
    isDark
      ? 'https://{s}.basemaps.cartocdn.com/light_all/{z}/{x}/{y}{r}.png'
      : 'https://{s}.basemaps.cartocdn.com/dark_all/{z}/{x}/{y}{r}.png',
    { attribution: '© OpenStreetMap © CARTO' }
  );
  if (window.map) window.tileLayer.addTo(window.map);
  if (typeof refreshLayerStyles === 'function') refreshLayerStyles();
}

function togglePanel() {
  const panel = document.getElementById('left-panel');
  if (!panel) return;
  setSidebarCollapsed(!panel.classList.contains('collapsed'));
}

(function () {
  let saved = 'dark';
  try { saved = localStorage.getItem('theme') || 'dark'; } catch (_) {}
  document.documentElement.setAttribute('data-theme', saved);
  if (saved === 'light') {
    const moon = document.getElementById('theme-icon-moon');
    const sun = document.getElementById('theme-icon-sun');
    if (moon) moon.style.display = 'none';
    if (sun) sun.style.display = 'flex';
  }
})();
