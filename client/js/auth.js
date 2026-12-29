const AUTH_TOKEN_KEY = 'kgp_auth_token';
const AUTH_USER_KEY = 'kgp_auth_user';
const AUTH_EMAIL_KEY = 'kgp_auth_email';

let isLoggedIn = false;
let currentUser = null;
let currentEmail = null;
let wasSidebarCollapsed = false;

const getStartedBtn = document.getElementById('get-started-btn');
const profileRow = document.getElementById('auth-profile-row');
const avatarEl = document.getElementById('auth-avatar');
const usernameLabel = document.getElementById('auth-username-label');
const profileBtn = document.getElementById('auth-profile-btn');

const authModal = document.getElementById('auth-modal');
const authClose = document.getElementById('auth-modal-close');
const loginCard = document.getElementById('auth-card-login');
const registerCard = document.getElementById('auth-card-register');
const loginErr = document.getElementById('auth-modal-error');
const regErr = document.getElementById('auth-modal-error-reg');
const loginInput = document.getElementById('auth-modal-login-input');
const loginPass = document.getElementById('auth-modal-login-pass');
const regEmail = document.getElementById('auth-modal-reg-email');
const regUsername = document.getElementById('auth-modal-reg-username');
const regPass = document.getElementById('auth-modal-reg-pass');
const regPass2 = document.getElementById('auth-modal-reg-pass2');
const loginBtn = document.getElementById('auth-card-login-btn');
const regBtn = document.getElementById('auth-card-reg-btn');
const switchToReg = document.getElementById('auth-switch-to-register');
const switchToLogin = document.getElementById('auth-switch-to-login');

const profileModal = document.getElementById('profile-modal');
const profileClose = document.getElementById('profile-modal-close');
const profileAvatar = document.getElementById('profile-avatar');
const profileNameEl = document.getElementById('profile-username');
const profileEmailEl = document.getElementById('profile-email');
const logoutBtn = document.getElementById('profile-logout-btn');

function applyAvatar(el, name) {
  if (el) el.textContent = name && name.length ? name[0].toUpperCase() : '?';
}

function setSidebarCollapsed(collapsed) {
  const panel = document.getElementById('left-panel');
  const btn = document.getElementById('collapse-btn');
  const expandBtn = document.getElementById('expand-btn');
  if (panel) panel.classList.toggle('collapsed', collapsed);
  if (btn) {
    btn.innerHTML = collapsed
      ? '<svg width="14" height="14" viewBox="0 0 14 14" fill="none"><path d="M5 2L10 7L5 12" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/></svg>'
      : '<svg width="14" height="14" viewBox="0 0 14 14" fill="none"><path d="M9 2L4 7L9 12" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/></svg>';
    btn.title = collapsed ? 'Expand sidebar' : 'Collapse sidebar';
  }
  if (expandBtn) expandBtn.style.display = collapsed ? 'flex' : 'none';
  setTimeout(() => { if (window.map) window.map.invalidateSize(); }, 350);
}

function clearAuthInputs() {
  [loginInput, loginPass, regEmail, regUsername, regPass, regPass2].forEach(el => {
    if (el) el.value = '';
  });
}

function showModal(modal) {
  const panel = document.getElementById('left-panel');
  wasSidebarCollapsed = !!(panel && panel.classList.contains('collapsed'));
  if (modal) modal.style.display = 'flex';
  setSidebarCollapsed(true);
  clearAuthInputs();
}

function hideModal(modal) {
  if (modal) modal.style.display = 'none';
  if (!wasSidebarCollapsed) setSidebarCollapsed(false);
}

function switchAuthCard(mode) {
  clearAuthInputs();
  if (loginCard) loginCard.style.display = mode === 'login' ? 'block' : 'none';
  if (registerCard) registerCard.style.display = mode === 'register' ? 'block' : 'none';
  if (loginErr) loginErr.textContent = '';
  if (regErr) regErr.textContent = '';
}

function clearStoredAuth() {
  localStorage.removeItem(AUTH_TOKEN_KEY);
  localStorage.removeItem(AUTH_USER_KEY);
  localStorage.removeItem(AUTH_EMAIL_KEY);
}

async function initAuth() {
  const savedToken = localStorage.getItem(AUTH_TOKEN_KEY);
  const savedUser = localStorage.getItem(AUTH_USER_KEY);
  const savedEmail = localStorage.getItem(AUTH_EMAIL_KEY);

  if (savedToken && savedUser) {
    try {
      const resp = await fetch(API_BASE + '/auth/validate', {
        headers: { Authorization: 'Bearer ' + savedToken }
      });
      const data = await resp.json();
      if (resp.ok && data && data.valid) {
        isLoggedIn = true;
        currentUser = savedUser;
        currentEmail = savedEmail || '';
        applyAuthState();
        return;
      }
    } catch (_) {}
    clearStoredAuth();
  }
  applyAuthState();
}

function applyAuthState() {
  if (isLoggedIn && currentUser) {
    if (getStartedBtn) getStartedBtn.style.display = 'none';
    if (profileRow) profileRow.style.display = 'flex';
    if (usernameLabel) usernameLabel.textContent = currentUser;
    applyAvatar(avatarEl, currentUser);
    updateIndoorAccess(true);
    return;
  }
  if (getStartedBtn) getStartedBtn.style.display = 'block';
  if (profileRow) profileRow.style.display = 'none';
  updateIndoorAccess(false);
}

function updateIndoorAccess(access) {
  document.querySelectorAll('.room-select-wrap').forEach(wrap => {
    const inp = wrap.querySelector('input');
    const old = wrap.querySelector('.room-lock-overlay');
    if (old) old.remove();

    if (!access) {
      if (inp) {
        if (!inp.dataset.origPlaceholder) inp.dataset.origPlaceholder = inp.placeholder;
        inp.disabled = true;
        inp.placeholder = 'Log in for room navigation';
        inp.value = '';
      }
      const overlay = document.createElement('div');
      overlay.className = 'room-lock-overlay';
      overlay.addEventListener('click', (e) => {
        e.stopPropagation();
        if (getStartedBtn) getStartedBtn.click();
      });
      wrap.appendChild(overlay);
    } else if (inp) {
      inp.placeholder = inp.dataset.origPlaceholder || 'Main gate';
    }
  });

  if (typeof getSearchState !== 'function') return;
  const ss = getSearchState();
  if (!access) {
    ss.origin.room = null;
    ss.dest.room = null;
    return;
  }

  ['origin', 'dest'].forEach(key => {
    const inp = document.getElementById(key === 'origin' ? 'origin-room-input' : 'dest-room-input');
    const bld = ss[key] && ss[key].building;
    if (bld && window._roomUpdate) {
      window._roomUpdate.updateRoomWrap(key, bld);
    } else if (inp) {
      inp.disabled = true;
      inp.placeholder = 'Select a building first';
    }
  });
}

function validateRegister(email, username, pass, pass2) {
  if (!email || !username || !pass || !pass2) return 'Fill all fields';
  if (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email)) return 'Invalid email format';
  if (username.length < 3 || username.length > 20) return 'Username must be 3-20 characters';
  if (!/^[a-zA-Z]/.test(username)) return 'Username must start with a letter';
  if (!/^[a-zA-Z][a-zA-Z0-9_.]*$/.test(username)) return 'Username: letters, numbers, underscore, or dot only';
  if (pass.length < 8) return 'Password must be at least 8 characters';
  if (pass !== pass2) return 'Passwords do not match';
  return null;
}

async function fetchEmail(token) {
  try {
    const resp = await fetch(API_BASE + '/auth/me', {
      headers: { Authorization: 'Bearer ' + token }
    });
    const data = await resp.json();
    if (resp.ok && data && data.email) {
      localStorage.setItem(AUTH_EMAIL_KEY, data.email);
      currentEmail = data.email;
    }
  } catch (_) {}
}

function onAuthSuccess(token, username, loginId) {
  localStorage.setItem(AUTH_TOKEN_KEY, token);
  localStorage.setItem(AUTH_USER_KEY, username);
  if (loginId && loginId.includes('@')) {
    localStorage.setItem(AUTH_EMAIL_KEY, loginId);
    currentEmail = loginId;
  } else {
    localStorage.removeItem(AUTH_EMAIL_KEY);
    currentEmail = '';
    fetchEmail(token);
  }
  isLoggedIn = true;
  currentUser = username;
  clearAuthInputs();
  hideModal(authModal);
  applyAuthState();
}

async function submitAuth(url, payload, errEl, fallbackMsg, loginId) {
  if (errEl) errEl.textContent = '';
  try {
    const resp = await fetch(API_BASE + url, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(payload)
    });
    const data = await resp.json();
    if (!resp.ok) {
      if (errEl) errEl.textContent = data.error || fallbackMsg;
      return;
    }
    onAuthSuccess(data.token, data.username, loginId);
  } catch (_) {
    if (errEl) errEl.textContent = 'Server unreachable';
  }
}

if (getStartedBtn) getStartedBtn.addEventListener('click', () => {
  showModal(authModal);
  switchAuthCard('login');
});

if (profileBtn) profileBtn.addEventListener('click', () => {
  if (!isLoggedIn || !currentUser) return;
  applyAvatar(profileAvatar, currentUser);
  if (profileNameEl) profileNameEl.textContent = currentUser;
  if (profileEmailEl) profileEmailEl.textContent = currentEmail || '';
  showModal(profileModal);
});

if (authClose) authClose.addEventListener('click', () => hideModal(authModal));
if (profileClose) profileClose.addEventListener('click', () => hideModal(profileModal));
[authModal, profileModal].forEach(m => {
  if (m) m.addEventListener('click', e => { if (e.target === m) hideModal(m); });
});

if (switchToReg) switchToReg.addEventListener('click', e => { e.preventDefault(); switchAuthCard('register'); });
if (switchToLogin) switchToLogin.addEventListener('click', e => { e.preventDefault(); switchAuthCard('login'); });

if (loginBtn) loginBtn.addEventListener('click', () => {
  const login = (loginInput ? loginInput.value : '').trim();
  const password = loginPass ? loginPass.value : '';
  if (!login || !password) {
    if (loginErr) loginErr.textContent = 'Fill all fields';
    return;
  }
  submitAuth('/auth/login', { login, password }, loginErr, 'Login failed', login);
});

if (regBtn) regBtn.addEventListener('click', () => {
  const email = (regEmail ? regEmail.value : '').trim();
  const username = (regUsername ? regUsername.value : '').trim();
  const password = regPass ? regPass.value : '';
  const pass2 = regPass2 ? regPass2.value : '';
  const errMsg = validateRegister(email, username, password, pass2);
  if (errMsg) {
    if (regErr) regErr.textContent = errMsg;
    return;
  }
  submitAuth('/auth/register', { email, username, password }, regErr, 'Registration failed', email);
});

[loginInput, loginPass].forEach(el => {
  if (el) el.addEventListener('keydown', e => { if (e.key === 'Enter' && loginBtn) loginBtn.click(); });
});
[regEmail, regUsername, regPass, regPass2].forEach(el => {
  if (el) el.addEventListener('keydown', e => { if (e.key === 'Enter' && regBtn) regBtn.click(); });
});

if (logoutBtn) logoutBtn.addEventListener('click', async () => {
  const token = localStorage.getItem(AUTH_TOKEN_KEY);
  if (token) {
    try {
      await fetch(API_BASE + '/auth/logout', {
        method: 'POST',
        headers: { Authorization: 'Bearer ' + token }
      });
    } catch (_) {}
  }
  clearStoredAuth();
  isLoggedIn = false;
  currentUser = null;
  currentEmail = null;
  hideModal(profileModal);
  applyAuthState();
});

document.addEventListener('DOMContentLoaded', () => {
  initAuth().then(() => {
    if (isLoggedIn && !currentEmail) {
      const token = localStorage.getItem(AUTH_TOKEN_KEY);
      if (token) fetchEmail(token);
    }
  });
});
