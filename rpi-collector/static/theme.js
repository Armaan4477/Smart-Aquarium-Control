(function () {
    const saved = localStorage.getItem('aquarium_theme');
    if (saved === 'dark') {
        document.documentElement.setAttribute('data-theme', 'dark');
    }
})();

const SUN_SVG = '<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="5"></circle><line x1="12" y1="1" x2="12" y2="3"></line><line x1="12" y1="21" x2="12" y2="23"></line><line x1="4.22" y1="4.22" x2="5.64" y2="5.64"></line><line x1="18.36" y1="18.36" x2="19.78" y2="19.78"></line><line x1="1" y1="12" x2="3" y2="12"></line><line x1="21" y1="12" x2="23" y2="12"></line><line x1="4.22" y1="19.78" x2="5.64" y2="18.36"></line><line x1="18.36" y1="5.64" x2="19.78" y2="4.22"></line></svg>';
const MOON_SVG = '<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79z"></path></svg>';

function updateThemeButtons() {
    const isDark = document.documentElement.getAttribute('data-theme') === 'dark';
    document.querySelectorAll('button[onclick="toggleTheme()"]').forEach(btn => {
        btn.innerHTML = isDark ? SUN_SVG : MOON_SVG;
        btn.title = isDark ? 'Switch to Light Mode' : 'Switch to Dark Mode';
        btn.setAttribute('aria-label', btn.title);
    });
}

let _espClockBaseMs = null;
let _espClockSyncedAt = 0;
let _espClockTimer = null;

function _parseEspTs(ts) {
    if (!ts) return null;
    const m = ts.match(/^(\d{2})\/(\d{2})\/(\d{4})\s+(\d{2}):(\d{2}):(\d{2})$/);
    if (!m) return null;
    return new Date(+m[3], +m[2] - 1, +m[1], +m[4], +m[5], +m[6]).getTime();
}

function _formatEspTs(ms) {
    const dt = new Date(ms);
    const pad = n => String(n).padStart(2, '0');
    return `${pad(dt.getDate())}/${pad(dt.getMonth() + 1)}/${dt.getFullYear()} ${pad(dt.getHours())}:${pad(dt.getMinutes())}:${pad(dt.getSeconds())}`;
}

function _ensureHeaderClockPill() {
    const controls = document.querySelector('.header-controls');
    if (!controls) return null;
    let span = document.getElementById('header-esp-time');
    if (!span) {
        const pill = document.createElement('span');
        pill.className = 'status-pill';
        pill.id = 'esp-clock-pill';
        pill.title = 'ESP32 RTC Time';
        span = document.createElement('span');
        span.id = 'header-esp-time';
        span.textContent = '--:--:--';
        pill.appendChild(span);
        controls.insertBefore(pill, controls.firstChild);
    }
    return span;
}

function _tickHeaderClock() {
    if (document.hidden || _espClockBaseMs === null) return;
    const span = document.getElementById('header-esp-time');
    if (span) span.textContent = _formatEspTs(_espClockBaseMs + (Date.now() - _espClockSyncedAt));
}

function _stopHeaderClock() {
    if (_espClockTimer) {
        clearInterval(_espClockTimer);
        _espClockTimer = null;
    }
}

window.syncHeaderEspClock = function (ts) {
    const span = _ensureHeaderClockPill();
    if (!span) return;
    const parsed = _parseEspTs(ts);
    if (parsed === null) {
        span.textContent = ts || '--';
        return;
    }
    _espClockBaseMs = parsed;
    _espClockSyncedAt = Date.now();
    sessionStorage.setItem('esp_clock_base', String(_espClockBaseMs));
    sessionStorage.setItem('esp_clock_synced', String(_espClockSyncedAt));
    _tickHeaderClock();
    if (!_espClockTimer && !document.hidden) {
        _espClockTimer = setInterval(_tickHeaderClock, 1000);
    }
};

document.addEventListener('visibilitychange', () => {
    if (document.hidden) {
        _stopHeaderClock();
    } else if (_espClockBaseMs !== null) {
        _tickHeaderClock();
        if (!_espClockTimer) _espClockTimer = setInterval(_tickHeaderClock, 1000);
    }
});

window.addEventListener('pagehide', _stopHeaderClock);

const EYE_OPEN_SVG = '<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"></path><circle cx="12" cy="12" r="3"></circle></svg>';
const EYE_CLOSED_SVG = '<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M17.94 17.94A10.07 10.07 0 0 1 12 20c-7 0-11-8-11-8a18.45 18.45 0 0 1 5.06-5.94"></path><path d="M9.9 4.24A9.12 9.12 0 0 1 12 4c7 0 11 8 11 8a18.5 18.5 0 0 1-2.16 3.19"></path><line x1="1" y1="1" x2="23" y2="23"></line></svg>';

function enhancePasswordInputs() {
    document.querySelectorAll('input[type="password"]').forEach(inp => {
        if (inp.parentElement && inp.parentElement.classList.contains('password-wrapper')) return;
        const wrap = document.createElement('div');
        wrap.className = 'password-wrapper';
        inp.parentNode.insertBefore(wrap, inp);
        wrap.appendChild(inp);
        const btn = document.createElement('button');
        btn.type = 'button';
        btn.className = 'password-toggle';
        btn.setAttribute('aria-label', 'Toggle password visibility');
        btn.innerHTML = EYE_OPEN_SVG;
        btn.onclick = () => {
            const show = inp.type === 'password';
            inp.type = show ? 'text' : 'password';
            btn.innerHTML = show ? EYE_CLOSED_SVG : EYE_OPEN_SVG;
        };
        wrap.appendChild(btn);
    });
}

document.addEventListener('DOMContentLoaded', () => {
    updateThemeButtons();
    enhancePasswordInputs();
    _ensureHeaderClockPill();
    const cachedBase = sessionStorage.getItem('esp_clock_base');
    const cachedSynced = sessionStorage.getItem('esp_clock_synced');
    if (cachedBase && cachedSynced) {
        _espClockBaseMs = parseInt(cachedBase, 10);
        _espClockSyncedAt = parseInt(cachedSynced, 10);
        _tickHeaderClock();
        if (!_espClockTimer && !document.hidden) _espClockTimer = setInterval(_tickHeaderClock, 1000);
    } else if (window.location.pathname !== '/') {
        fetch('/api/esp32/status')
            .then(r => r.ok ? r.json() : null)
            .then(d => { if (d && d.timestamp) window.syncHeaderEspClock(d.timestamp); })
            .catch(() => {});
    }
});

function toggleTheme() {
    const isDark = document.documentElement.getAttribute('data-theme') === 'dark';
    const next = !isDark;
    if (next) {
        document.documentElement.setAttribute('data-theme', 'dark');
    } else {
        document.documentElement.removeAttribute('data-theme');
    }
    localStorage.setItem('aquarium_theme', next ? 'dark' : 'light');
    updateThemeButtons();
    // Best-effort sync to ESP32 on demand
    fetch('/api/esp32/themeConfig', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ isDarkMode: next })
    }).catch(() => {});
}

function showToast(msg, type) {
    let t = document.getElementById('toast');
    if (!t) {
        t = document.createElement('div');
        t.id = 'toast';
        document.body.appendChild(t);
    }
    t.textContent = msg;
    t.className = 'show ' + (type || '');
    clearTimeout(t._timer);
    t._timer = setTimeout(() => { t.className = ''; }, 3200);
}

async function apiJson(url, opts) {
    const res = await fetch(url, opts);
    let data = {};
    try { data = await res.json(); } catch (e) {}
    if (!res.ok) {
        throw new Error(data.error || data.message || ('HTTP ' + res.status));
    }
    return data;
}

window.initDirtyTracker = function (cfg) {
    const cards = (Array.isArray(cfg.cards) ? cfg.cards : [cfg.card])
        .map(id => typeof id === 'string' ? document.getElementById(id) : id)
        .filter(Boolean);
    const btns = (Array.isArray(cfg.btns) ? cfg.btns : [cfg.btn])
        .map(id => typeof id === 'string' ? document.getElementById(id) : id)
        .filter(Boolean);
    const defaultLabel = cfg.defaultLabel || (btns[0] ? btns[0].textContent : 'Save');
    const pendingLabel = cfg.pendingLabel || 'Save Changes';
    let baseline = null;
    let isDirty = false;

    function update() {
        if (baseline === null) return;
        const cur = cfg.getSnapshot();
        isDirty = cur !== baseline;
        cards.forEach(c => c.classList.toggle('changed-indicator', isDirty));
        btns.forEach(b => {
            b.classList.toggle('changes-pending', isDirty);
            b.textContent = isDirty ? pendingLabel : defaultLabel;
        });
    }

    cards.forEach(c => {
        c.addEventListener('input', update);
        c.addEventListener('change', update);
    });

    document.querySelectorAll('a[href="/devicesettings"], a[href="/"]').forEach(a => {
        a.addEventListener('click', (e) => {
            if (isDirty && !confirm('You have unsaved changes. Are you sure you want to leave?')) {
                e.preventDefault();
            }
        });
    });

    return {
        markSaved() {
            baseline = cfg.getSnapshot();
            update();
        },
        check: update
    };
};

window.startLocalResourcePoll = function (url, onData, intervalMs) {
    const ms = Math.max(2000, intervalMs || 5000);
    let timer = null;
    let inFlight = false;

    async function tick() {
        if (document.hidden || inFlight) return;
        inFlight = true;
        try {
            const d = await apiJson(url);
            if (typeof onData === 'function') onData(d);
        } catch (e) {
        } finally {
            inFlight = false;
        }
    }

    function start() {
        if (!timer && !document.hidden) timer = setInterval(tick, ms);
    }

    function stop() {
        if (timer) {
            clearInterval(timer);
            timer = null;
        }
    }

    document.addEventListener('visibilitychange', () => {
        if (document.hidden) {
            stop();
        } else {
            tick();
            start();
        }
    });

    window.addEventListener('pagehide', stop);
    start();
    return { tick, stop, start };
};

window.startLocalLivePoll = function (onUpdate, intervalMs) {
    return window.startLocalResourcePoll('/api/live_status', (d) => {
        if (d && d.timestamp && window.syncHeaderEspClock) {
            window.syncHeaderEspClock(d.timestamp);
        }
        if (typeof onUpdate === 'function') onUpdate(d);
    }, intervalMs);
};
