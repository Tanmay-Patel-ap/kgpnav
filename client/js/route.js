let routeLines = [];

async function fetchAndDrawRoute(originBuilding, destBuilding, originRoom, destRoom) {
  clearRoute();
  setStatus('ROUTING...');

  const hasIndoor = !!(originRoom || destRoom);
  if (hasIndoor && !localStorage.getItem('kgp_auth_token')) {
    setStatus('LOG IN FOR INDOOR ROUTING');
    return;
  }

  try {
    const data = hasIndoor
      ? await API.getCombinedRoute(originBuilding.id, originRoom || '', destBuilding.id, destRoom || '')
      : await API.getRoute(originBuilding.id, destBuilding.id);

    if (!data || !Array.isArray(data.path) || data.path.length === 0) {
      setStatus('NO ROUTE FOUND');
      return;
    }

    drawRouteLine(data.path);
    showSidebar();

    resetAllBuildings();
    highlightBuilding(originBuilding.name, 'route', false);
    highlightBuilding(destBuilding.name, 'route', false);

    const bounds = data.path
      .filter(p => p && typeof p.lat === 'number' && typeof p.lon === 'number')
      .map(p => [p.lat, p.lon]);
    if (bounds.length >= 2) {
      window.map.fitBounds(bounds, { padding: [60, 60] });
    } else if (bounds.length === 1) {
      window.map.flyTo(bounds[0], 18, { duration: 0.8 });
    }

    if (data.steps) {
      updateSidebarCombined(originBuilding, destBuilding, data);
    } else {
      updateSidebar(originBuilding, destBuilding, data);
    }

    const oc = document.getElementById('outdoor-content');
    if (oc) oc.classList.add('search-collapsed');
    setStatus('ROUTE ACTIVE');
  } catch (err) {
    console.error(err);
    const msg = err && err.message ? err.message : '';
    if (msg.includes('401')) setStatus('SESSION EXPIRED - PLEASE LOG IN');
    else if (msg.includes('404')) setStatus('ROUTE NOT FOUND');
    else setStatus('ERROR - CHECK SERVER');
  }
}

function drawRouteLine(path) {
  if (!Array.isArray(path) || path.length < 2 || !window.map) return;
  const latlngs = path
    .filter(p => p && typeof p.lat === 'number' && typeof p.lon === 'number')
    .map(p => [p.lat, p.lon]);
  if (latlngs.length < 2) return;

  routeLines.push(L.polyline(latlngs, {
    color: '#00d4ff',
    weight: 4,
    opacity: 0.9,
    lineJoin: 'round',
    lineCap: 'round'
  }).addTo(window.map));

  routeLines.push(L.polyline(latlngs, {
    color: '#00d4ff',
    weight: 2,
    opacity: 0.5,
    dashArray: '8 8'
  }).addTo(window.map));
}

function clearRoute() {
  if (window.map) {
    routeLines.forEach(line => { try { window.map.removeLayer(line); } catch (_) {} });
    routeLines = [];
  }
  hideSidebar();
  resetAllBuildings();
}
