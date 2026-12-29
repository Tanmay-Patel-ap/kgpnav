const API_BASE = (window.location.origin && window.location.protocol.startsWith('http'))
  ? window.location.origin
  : 'http://127.0.0.1:8080';

function escapeHtml(s) {
  if (typeof s !== 'string') return '';
  return s
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&#39;');
}

async function apiFetch(path) {
  const headers = {};
  const token = localStorage.getItem('kgp_auth_token');
  if (token) headers.Authorization = 'Bearer ' + token;

  let res;
  try {
    res = await fetch(API_BASE + path, { headers });
  } catch (e) {
    throw new Error(`Network error (${e.message})`);
  }

  if (!res.ok) {
    let body = '';
    try { body = await res.text(); } catch (_) {}
    throw new Error(`API error ${res.status}: ${body || res.statusText}`);
  }

  const data = await res.json();
  if (data && data.error) throw new Error(data.error);
  return data;
}

const API = {
  getBuildings: () => apiFetch('/buildings'),
  getRoute: (fromId, toId) => apiFetch(`/route?from=${fromId}&to=${toId}`),
  getIndoorBuildings: () => apiFetch('/indoor'),
  getIndoorGraph: (prefix) => apiFetch(`/indoor/graph?b=${encodeURIComponent(prefix)}`),
  getCombinedRoute: (fromBld, fromRoom, toBld, toRoom) => {
    const q = `from_bld=${fromBld}&from_room=${encodeURIComponent(fromRoom || '')}&to_bld=${toBld}&to_room=${encodeURIComponent(toRoom || '')}`;
    return apiFetch(`/combined-route?${q}`);
  }
};
