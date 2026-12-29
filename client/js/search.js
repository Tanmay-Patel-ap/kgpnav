const searchState = {
  origin: { building: null, room: null },
  dest: { building: null, room: null }
};

let indoorBuildingsMap = {};
let roomData = { origin: [], dest: [] };
let roomReqId = { origin: 0, dest: 0 };

const originInput = document.getElementById('origin-input');
const destInput = document.getElementById('dest-input');
const originDropdown = document.getElementById('origin-dropdown');
const destDropdown = document.getElementById('dest-dropdown');
const originRoomInp = document.getElementById('origin-room-input');
const destRoomInp = document.getElementById('dest-room-input');
const originRoomDrop = document.getElementById('origin-room-dropdown');
const destRoomDrop = document.getElementById('dest-room-dropdown');

function initSearch(buildingDatabase, indoorList) {
  if (!originInput || !destInput || !originDropdown || !destDropdown) return;
  if (Array.isArray(indoorList)) {
    indoorList.forEach(ib => { indoorBuildingsMap[ib.id] = ib; });
  }
  wireField(originInput, originDropdown, 'origin', buildingDatabase);
  wireField(destInput, destDropdown, 'dest', buildingDatabase);
  wireRoomField(originRoomInp, originRoomDrop, 'origin');
  wireRoomField(destRoomInp, destRoomDrop, 'dest');
}

function wireField(input, dropdown, key, db) {
  if (!input || !dropdown || !Array.isArray(db)) return;

  input.addEventListener('input', () => {
    const q = input.value.trim().toLowerCase();
    searchState[key].building = null;
    searchState[key].room = null;
    updateRoomWrap(key, null);
    dropdown.innerHTML = '';
    if (!q) return;

    db.filter(b => b && b.name && b.name.toLowerCase().includes(q))
      .slice(0, 8)
      .forEach(b => {
        const div = document.createElement('div');
        div.className = 'dropdown-item';
        div.textContent = b.name;
        div.addEventListener('mousedown', e => {
          e.preventDefault();
          selectBuilding(input, dropdown, key, b);
        });
        dropdown.appendChild(div);
      });
  });

  input.addEventListener('keydown', e => {
    if (e.key === 'Escape') { dropdown.innerHTML = ''; input.blur(); }
    if (e.key === 'Enter') {
      const first = dropdown.querySelector('.dropdown-item');
      if (first) first.dispatchEvent(new Event('mousedown'));
    }
  });

  input.addEventListener('blur', () => {
    setTimeout(() => { dropdown.innerHTML = ''; }, 150);
  });
}

function wireRoomField(input, dropdown, key) {
  if (!input || !dropdown) return;
  const hide = () => { dropdown.innerHTML = ''; };

  input.addEventListener('input', () => {
    const q = input.value.trim().toLowerCase();
    hide();
    searchState[key].room = null;
    const nodes = roomData[key] || [];
    if (!q || !nodes.length) return;

    nodes.forEach(n => {
      if (!n.name || !n.name.toLowerCase().includes(q)) return;
      const div = document.createElement('div');
      div.className = 'room-dropdown-item';
      const block = n.block || 'Block ' + ((n.blockIdx || 0) + 1);
      const floor = n.floor === 0 ? 'Ground Floor' : 'Floor ' + n.floor;
      div.innerHTML = escapeHtml(n.name) + '<span class="room-sub">' + escapeHtml(block) + ', ' + escapeHtml(floor) + '</span>';
      div.addEventListener('mousedown', e => {
        e.preventDefault();
        input.value = n.name;
        searchState[key].room = n.id;
        hide();
      });
      dropdown.appendChild(div);
    });
  });

  input.addEventListener('keydown', e => {
    if (e.key === 'Escape') { hide(); input.blur(); }
    if (e.key === 'Enter') {
      const first = dropdown.querySelector('.room-dropdown-item');
      if (first) first.dispatchEvent(new Event('mousedown'));
    }
  });

  input.addEventListener('blur', () => { setTimeout(hide, 150); });
}

function selectBuilding(input, dropdown, key, building) {
  if (!building || !building.name) return;
  searchState[key].building = building;
  searchState[key].room = null;
  input.value = building.name;
  dropdown.innerHTML = '';

  if (window.map) window.map.flyTo([building.lat, building.lon], 18, { duration: 1 });

  resetAllBuildings();
  if (searchState.origin.building) {
    highlightBuilding(searchState.origin.building.name, 'selected', key === 'origin');
  }
  if (searchState.dest.building && (!searchState.origin.building || searchState.dest.building.name !== searchState.origin.building.name)) {
    highlightBuilding(searchState.dest.building.name, 'selected', key === 'dest');
  }

  setStatus(`${key === 'origin' ? 'FROM' : 'TO'}: ${building.name}`);
  updateRoomWrap(key, building);
}

function updateRoomWrap(key, building) {
  const inp = key === 'origin' ? originRoomInp : destRoomInp;
  if (!inp) return;

  roomData[key] = [];
  roomReqId[key]++;

  if (!building) {
    inp.disabled = true;
    inp.placeholder = 'Select a building first';
    inp.value = '';
    searchState[key].room = null;
    return;
  }

  if (!localStorage.getItem('kgp_auth_token')) {
    inp.disabled = true;
    inp.placeholder = 'Log in for room navigation';
    inp.value = '';
    searchState[key].room = null;
    return;
  }

  const indoorInfo = indoorBuildingsMap[building.id];
  if (!indoorInfo) {
    inp.disabled = true;
    inp.placeholder = 'No indoor data';
    inp.value = '';
    searchState[key].room = null;
    return;
  }

  inp.disabled = true;
  inp.placeholder = 'Loading...';
  inp.value = '';
  searchState[key].room = null;

  const reqId = roomReqId[key];
  API.getIndoorGraph(indoorInfo.prefix)
    .then(graph => {
      if (reqId !== roomReqId[key]) return;
      if (!graph || !Array.isArray(graph.nodes) || !graph.nodes.length) {
        inp.placeholder = 'No rooms';
        inp.disabled = true;
        return;
      }
      roomData[key] = graph.nodes.filter(n => n.id && n.type !== 'entrance');
      inp.value = 'Main gate';
      inp.disabled = false;
    })
    .catch(() => {
      if (reqId === roomReqId[key]) inp.placeholder = 'Failed to load';
    });
}

window._roomUpdate = { updateRoomWrap };

function getSearchState() {
  return searchState;
}
